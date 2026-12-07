#include "SpaceProcessor.h"
#include "SpaceEditor.h"

namespace
{
    inline float dbToGain (float db) noexcept { return std::exp (db * 0.11512925f); }
    inline float gainToDb (float g) noexcept  { return 8.6858896f * std::log (std::max (g, 1.0e-9f)); }

    inline float softClip (float u) noexcept // never exceeds +-1
    {
        constexpr float t = 0.85f;
        const float a = std::abs (u);
        if (a <= t) return u;
        return std::copysign (t + (1.0f - t) * std::tanh ((a - t) / (1.0f - t)), u);
    }

    struct Preset
    {
        const char* name;
        float space, verb, size, decay, pre, tone, lowcut, mod;
        float delay; int sync; float feedback, dtone, drive; bool ping;
        float duck, width;
    };

    // sync: 0 1/2, 1 1/4D, 2 1/4, 3 1/4T, 4 1/8D, 5 1/8, 6 1/8T, 7 1/16
    const Preset presets[] = {
        //  name                   space verb size decay  pre  tone  lowcut mod  dly sync fb  dtone drv  ping  duck width
        { "Dark Space",             50,  45,  70,  3.5f,  30,  35,  300,  30,  25, 4,  35,  40,  30, true,  45, 140 },
        { "Rage Wide",              55,  35,  55,  2.2f,  20,  60,  350,  40,  35, 5,  30,  60,  20, true,  55, 170 },
        { "Underground Haze",       55,  60,  90,  6.0f,  60,  25,  250,  50,  30, 2,  45,  30,  50, false, 50, 150 },
        { "Plugg Bells",            50,  50,  60,  2.8f,  15,  70,  400,  35,  40, 6,  40,  65,  10, true,  35, 150 },
        { "Short Room Glue",        40,  40,  20,  0.7f,   5,  50,  200,  10,   0, 5,  20,  50,   0, false, 20, 110 },
        { "Dub Throw",              50,  20,  60,  2.0f,  20,  40,  300,  20,  70, 1,  65,  35,  60, true,  60, 140 },
        { "Master Polish (subtle)", 30,  30,  40,  1.4f,  20,  55,  450,  20,  10, 5,  20,  55,  10, true,  50, 115 },
        { "Huge Wash",              60,  80, 100, 10.0f,  80,  40,  300,  60,  30, 2,  50,  40,  30, true,  65, 180 },
    };
    constexpr int numPresets = (int) (sizeof (presets) / sizeof (presets[0]));

    // FDN line lengths (ms) at size = 1.0: mutually prime-ish so the echoes don't line up
    constexpr float baseLenMs[8] = { 31.7f, 37.3f, 41.9f, 46.1f, 53.3f, 59.4f, 67.1f, 73.9f };
    constexpr float diffMs[4]    = { 4.77f, 3.59f, 12.73f, 9.31f };
}

const juce::StringArray& GritSpaceProcessor::syncNames()
{
    static const juce::StringArray names { "1/2", "1/4 dotted", "1/4", "1/4 triplet", "1/8 dotted", "1/8", "1/8 triplet", "1/16" };
    return names;
}

float GritSpaceProcessor::syncBeats (int index)
{
    static constexpr float beats[] = { 2.0f, 1.5f, 1.0f, 2.0f / 3.0f, 0.75f, 0.5f, 1.0f / 3.0f, 0.25f };
    return beats[juce::jlimit (0, 7, index)];
}

GritSpaceProcessor::GritSpaceProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pSpace = get ("space"); pVerb = get ("verb"); pSize = get ("size"); pDecay = get ("decay");
    pPre = get ("predelay"); pTone = get ("tone"); pLowCut = get ("lowcut"); pMod = get ("mod");
    pDelay = get ("delay"); pSync = get ("sync"); pFeedback = get ("feedback"); pDTone = get ("dtone");
    pDrive = get ("ddrive"); pPing = get ("pingpong"); pDuck = get ("duck"); pWidth = get ("width");
    pOutput = get ("output"); pSafe = get ("safe");
    setCurrentProgram (0);
}

juce::AudioProcessorValueTreeState::ParameterLayout GritSpaceProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto pct = [] (const char* id, const char* name, float def, float max = 100.0f)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                   NormalisableRange<float> (0.0f, max, 0.1f), def, AudioParameterFloatAttributes().withLabel ("%"));
    };
    auto ranged = [] (const char* id, const char* name, float lo, float hi, float def, float skewCentre, const char* label, int decimals)
    {
        NormalisableRange<float> r (lo, hi, 0.0f);
        r.setSkewForCentre (skewCentre);
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
                   AudioParameterFloatAttributes().withLabel (label)
                       .withStringFromValueFunction ([decimals] (float v, int) { return String (v, decimals); }));
    };

    p.push_back (pct ("space",    "SPACE (macro)", 50.0f));
    // reverb
    p.push_back (pct ("verb",     "Reverb Level", 45.0f));
    p.push_back (pct ("size",     "Size", 70.0f));
    p.push_back (ranged ("decay",    "Decay",     0.3f, 12.0f, 3.5f, 2.5f, "s", 1));
    p.push_back (ranged ("predelay", "Pre-Delay", 0.0f, 150.0f, 30.0f, 30.0f, "ms", 0));
    p.push_back (pct ("tone",     "Reverb Tone", 35.0f));
    p.push_back (ranged ("lowcut",   "Low Cut",   60.0f, 800.0f, 300.0f, 250.0f, "Hz", 0));
    p.push_back (pct ("mod",      "Modulation", 30.0f));
    // delay
    p.push_back (pct ("delay",    "Delay Level", 25.0f));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "sync", 1 }, "Delay Time", syncNames(), 4));
    p.push_back (pct ("feedback", "Feedback", 35.0f, 95.0f));
    p.push_back (pct ("dtone",    "Delay Tone", 40.0f));
    p.push_back (pct ("ddrive",   "Delay Drive", 30.0f));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "pingpong", 1 }, "Ping-Pong", true));
    // mix
    p.push_back (pct ("duck",     "Duck", 45.0f));
    p.push_back (pct ("width",    "Width", 140.0f, 200.0f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output",
                     NormalisableRange<float> (-12.0f, 6.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB")));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "safe", 1 }, "Safe (no overs)", true));
    return { p.begin(), p.end() };
}

bool GritSpaceProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void GritSpaceProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    const auto ms = [this] (float m) { return (float) (m * 0.001 * sr); };

    preDelay.init ((int) ms (160.0f) + 4);
    for (int i = 0; i < numLines; ++i)
    {
        fdn[i].init ((int) ms (baseLenMs[i] * 2.0f + 6.0f) + 4); // room for size 2x + modulation
        dampState[i] = 0.0f;
    }
    for (int i = 0; i < 4; ++i)
    {
        diffusers[i].len = std::max (1.0f, ms (diffMs[i]));
        diffusers[i].d.init ((int) diffusers[i].len + 4);
    }
    lfoPhase[0] = 0.0f; lfoPhase[1] = 0.25f;
    revHp[0] = revHp[1] = 0.0f;

    for (auto& d : dly) d.init ((int) (sr * 4.2) + 4); // up to a 1/2 note at 30 BPM
    dlyTimeSmoothed = 0.0f;
    for (int ch = 0; ch < 2; ++ch) { fbLp[ch] = fbHp[ch] = fbHpIn[ch] = 0.0f; }
    duckEnv = 0.0f;

    for (int ch = 0; ch < 2; ++ch)
    {
        sendLp[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makeLowPass (sr, std::min (14000.0, sr * 0.45), 0.7071f);
        for (auto* f : { &sendHp1[ch], &sendHp2[ch], &sendLp[ch] }) f->reset();
    }
    lastLowCut = -1.0f;

    for (auto* s : { &wetGain, &verbGain, &delayGain, &widthAmt, &outGain, &fbAmt })
        s->reset (sr, 0.05);
    wetGain.setCurrentAndTargetValue (1.6f * std::pow (pSpace->load() * 0.01f, 1.3f));
    verbGain.setCurrentAndTargetValue (pVerb->load() * 0.01f);
    delayGain.setCurrentAndTargetValue (pDelay->load() * 0.01f);
    widthAmt.setCurrentAndTargetValue (pWidth->load() * 0.01f);
    outGain.setCurrentAndTargetValue (dbToGain (pOutput->load()));
    fbAmt.setCurrentAndTargetValue (pFeedback->load() * 0.01f);
}

void GritSpaceProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = std::min (buffer.getNumChannels(), 2);
    const int n = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, n);
    if (n == 0 || numCh == 0) return;

    // ---- tempo ----
    float bpm = fallbackBpm.load();
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm())
                if (*b > 20.0 && *b < 400.0) bpm = (float) *b;
    hostBpm.store (bpm);
    const float dlyTarget = juce::jlimit (16.0f, (float) dly[0].buf.size() - 8.0f,
                                          (float) (60.0 / bpm * syncBeats ((int) pSync->load()) * sr));
    if (dlyTimeSmoothed <= 0.0f) dlyTimeSmoothed = dlyTarget;
    delayMs.store (dlyTarget / (float) sr * 1000.0f);

    // ---- parameters ----
    const float lowCut = pLowCut->load();
    if (! juce::exactlyEqual (lowCut, lastLowCut))
    {
        const auto c = juce::dsp::IIR::ArrayCoefficients<float>::makeHighPass (sr, lowCut, 0.7071f);
        for (int ch = 0; ch < 2; ++ch) { *sendHp1[ch].coefficients = c; *sendHp2[ch].coefficients = c; }
        lastLowCut = lowCut;
    }
    wetGain.setTargetValue (1.6f * std::pow (pSpace->load() * 0.01f, 1.3f));
    verbGain.setTargetValue (pVerb->load() * 0.01f);
    delayGain.setTargetValue (pDelay->load() * 0.01f);
    widthAmt.setTargetValue (pWidth->load() * 0.01f);
    outGain.setTargetValue (dbToGain (pOutput->load()));
    fbAmt.setTargetValue (pFeedback->load() * 0.01f);

    const float sizeScale = 0.5f + 1.5f * pSize->load() * 0.01f;         // 0.5x .. 2x room
    const float t60 = pDecay->load();
    float fbGain[numLines];
    for (int i = 0; i < numLines; ++i)
    {
        fdnLen[i] = baseLenMs[i] * sizeScale * 0.001f * (float) sr;
        fbGain[i] = std::pow (10.0f, -3.0f * (fdnLen[i] / (float) sr) / t60);
    }
    const float toneHz = 1500.0f * std::pow (12.0f, pTone->load() * 0.01f); // 1.5 kHz .. 18 kHz damping
    const float dampA  = std::exp (-juce::MathConstants<float>::twoPi * std::min (toneHz, (float) sr * 0.45f) / (float) sr);
    const float preSamples = std::max (1.0f, pPre->load() * 0.001f * (float) sr);
    const float modDepth = pMod->load() * 0.01f * 0.0012f * (float) sr;      // up to +-1.2 ms
    const float lfoInc[2] = { 0.53f / (float) sr, 0.79f / (float) sr };

    const float dToneHz = 1200.0f * std::pow (10.0f, pDTone->load() * 0.01f); // 1.2 kHz .. 12 kHz in the feedback
    const float dLpA = std::exp (-juce::MathConstants<float>::twoPi * std::min (dToneHz, (float) sr * 0.45f) / (float) sr);
    const float dHpA = std::exp (-juce::MathConstants<float>::twoPi * 180.0f / (float) sr);
    const float drive = pDrive->load() * 0.01f;
    const float driveG = 1.0f + drive * 4.0f;
    const bool ping = pPing->load() > 0.5f;
    const float glide = 1.0f - std::exp (-1.0f / (0.08f * (float) sr));

    const float duckAmt = pDuck->load() * 0.01f;
    const float duckAtt = std::exp (-1.0f / (0.005f * (float) sr)), duckRel = std::exp (-1.0f / (0.300f * (float) sr));
    const bool safe = pSafe->load() > 0.5f;
    const float revHpA = std::exp (-juce::MathConstants<float>::twoPi * 40.0f / (float) sr);

    float maxDuck = 0.0f, wetPk = 0.0f, pk[2] { 0.0f, 0.0f };

    for (int i = 0; i < n; ++i)
    {
        float dry[2], send[2];
        for (int ch = 0; ch < 2; ++ch)
        {
            dry[ch] = buffer.getSample (std::min (ch, numCh - 1), i);
            send[ch] = sendLp[ch].processSample (sendHp2[ch].processSample (sendHp1[ch].processSample (dry[ch])));
        }

        // ================= REVERB =================
        const float monoIn = 0.5f * (send[0] + send[1]);
        float x = preDelay.read (preSamples);
        preDelay.push (monoIn);
        for (auto& ap : diffusers) // Schroeder allpass diffusion smears the attack into a dense cloud
        {
            const float delayed = ap.d.read (ap.len);
            const float v = x + ap.g * delayed;
            ap.d.push (v);
            x = delayed - ap.g * v;
        }

        float lineOut[numLines];
        for (int l = 0; l < numLines; ++l)
        {
            float len = fdnLen[l];
            if (l == 0 || l == 5) len += modDepth * std::sin (juce::MathConstants<float>::twoPi * lfoPhase[l == 0 ? 0 : 1]);
            lineOut[l] = fdn[l].read (std::max (1.0f, len));
        }
        lfoPhase[0] += lfoInc[0]; if (lfoPhase[0] >= 1.0f) lfoPhase[0] -= 1.0f;
        lfoPhase[1] += lfoInc[1]; if (lfoPhase[1] >= 1.0f) lfoPhase[1] -= 1.0f;

        // Householder feedback matrix: energy-preserving, every line feeds every other line
        float sum = 0.0f;
        for (int l = 0; l < numLines; ++l) sum += lineOut[l];
        sum *= 2.0f / (float) numLines;
        for (int l = 0; l < numLines; ++l)
        {
            float v = (lineOut[l] - sum) * fbGain[l];
            dampState[l] = v + dampA * (dampState[l] - v); // high-frequency damping in the loop
            const float inj = (l & 1) ? -x : x;
            fdn[l].push (dampState[l] + inj * 0.35f);
        }
        float revL = (lineOut[0] - lineOut[1] + lineOut[2] - lineOut[3] + lineOut[4] - lineOut[5] + lineOut[6] - lineOut[7]) * 0.35f;
        float revR = (lineOut[0] + lineOut[1] - lineOut[2] - lineOut[3] + lineOut[4] + lineOut[5] - lineOut[6] - lineOut[7]) * 0.35f;
        // gentle 40 Hz high-pass on the tail (no rumble build-up)
        revHp[0] = revL + revHpA * (revHp[0] - revL); revL -= revHp[0];
        revHp[1] = revR + revHpA * (revHp[1] - revR); revR -= revHp[1];

        // ================= DELAY =================
        dlyTimeSmoothed += glide * (dlyTarget - dlyTimeSmoothed);
        const float fb = fbAmt.getNextValue();
        float dOut[2];
        for (int ch = 0; ch < 2; ++ch) dOut[ch] = dly[ch].read (dlyTimeSmoothed);
        for (int ch = 0; ch < 2; ++ch)
        {
            // feedback path: tone low-pass, 180 Hz high-pass, tape-style drive (repeats get darker and dirtier)
            float f = ping ? dOut[1 - ch] : dOut[ch];
            fbLp[ch] = f + dLpA * (fbLp[ch] - f);
            f = fbLp[ch];
            const float hp = f - fbHpIn[ch] + dHpA * fbHp[ch];
            fbHpIn[ch] = f; fbHp[ch] = hp; f = hp;
            f = std::tanh (f * driveG) / driveG; // unity gain for quiet echoes, squashes loud ones: repeats always die out
            float in = ping ? (ch == 0 ? 0.5f * (send[0] + send[1]) : 0.0f) : send[ch];
            dly[ch].push (in + f * fb);
        }

        // ================= MIX =================
        const float vg = verbGain.getNextValue(), dg = delayGain.getNextValue();
        float wetL = revL * vg + dOut[0] * dg;
        float wetR = revR * vg + dOut[1] * dg;
        const float w = widthAmt.getNextValue();
        const float mid = 0.5f * (wetL + wetR), side = 0.5f * (wetL - wetR) * w;
        wetL = mid + side; wetR = mid - side;

        // ducking: the wet signal backs off while the beat is hitting and blooms in the gaps
        const float lvl = std::max (std::abs (dry[0]), std::abs (dry[1]));
        duckEnv = lvl + (lvl > duckEnv ? duckAtt : duckRel) * (duckEnv - lvl);
        const float envDb = gainToDb (duckEnv);
        const float duckDb = duckAmt * 15.0f * juce::jlimit (0.0f, 1.0f, (envDb + 30.0f) / 24.0f);
        maxDuck = std::max (maxDuck, duckDb);
        const float wg = wetGain.getNextValue() * dbToGain (-duckDb);
        wetL *= wg; wetR *= wg;
        wetPk = std::max (wetPk, std::max (std::abs (wetL), std::abs (wetR)));

        const float og = outGain.getNextValue();
        float outL = (dry[0] + wetL) * og, outR = (dry[1] + wetR) * og;
        if (safe) { outL = softClip (outL); outR = softClip (outR); }
        if (! std::isfinite (outL)) outL = 0.0f;
        if (! std::isfinite (outR)) outR = 0.0f;

        if (numCh == 1) buffer.setSample (0, i, 0.5f * (outL + outR));
        else { buffer.setSample (0, i, outL); buffer.setSample (1, i, outR); }
        pk[0] = std::max (pk[0], std::abs (outL)); pk[1] = std::max (pk[1], std::abs (outR));
    }

    meterDuckDb.store (maxDuck);
    meterWet.store (std::max (wetPk, meterWet.load() * 0.85f));
    meterOutL.store (std::max (pk[0], meterOutL.load() * 0.85f));
    meterOutR.store (std::max (pk[1], meterOutR.load() * 0.85f));
}

int GritSpaceProcessor::getNumPrograms() { return numPresets; }

const juce::String GritSpaceProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, numPresets) ? presets[index].name : "";
}

void GritSpaceProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, numPresets)) return;
    currentProgram = index;
    const auto& p = presets[index];
    auto set = [this] (const char* id, float v)
    {
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (v));
    };
    set ("space", p.space); set ("verb", p.verb); set ("size", p.size); set ("decay", p.decay);
    set ("predelay", p.pre); set ("tone", p.tone); set ("lowcut", p.lowcut); set ("mod", p.mod);
    set ("delay", p.delay); set ("sync", (float) p.sync); set ("feedback", p.feedback); set ("dtone", p.dtone);
    set ("ddrive", p.drive); set ("pingpong", p.ping ? 1.0f : 0.0f); set ("duck", p.duck); set ("width", p.width);
    snapshotPreset();
}

void GritSpaceProcessor::snapshotPreset()
{
    presetSnapshot.clear();
    for (auto* prm : getParameters()) presetSnapshot.push_back (prm->getValue());
}

bool GritSpaceProcessor::isPresetModified() const
{
    const auto& params = getParameters();
    if (presetSnapshot.size() != (size_t) params.size()) return false;
    for (int i = 0; i < params.size(); ++i)
        if (std::abs (params[i]->getValue() - presetSnapshot[(size_t) i]) > 1.0e-4f) return true;
    return false;
}

void GritSpaceProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    state.setProperty ("uiWidth", uiWidth.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void GritSpaceProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            currentProgram = state.getProperty ("program", 0);
            uiWidth.store ((int) state.getProperty ("uiWidth", 0));
            apvts.replaceState (state);
            snapshotPreset();
        }
}

juce::AudioProcessorEditor* GritSpaceProcessor::createEditor() { return new GritSpaceEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GritSpaceProcessor(); }

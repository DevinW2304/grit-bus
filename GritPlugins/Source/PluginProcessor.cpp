#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    struct Preset
    {
        const char* name;
        float input, sub, mud, bass, drive; int mode; float mix, punch, glue, air, width; bool monoBass;
        float clip; int clipStyle; float ceiling, output;
        float thump = 0.0f, dirt = 0.0f; // macros (left at 0 unless given)
    };

    // mode: 0 = Warm, 1 = Grit, 2 = Crush.  clipStyle: 0 = Soft, 1 = Hard
    const Preset presets[] = {
        //  name                 in  sub mud bass drv mode mix punch glue air width mono  clip sty  ceil   out
        { "Init",                0,  30, 25, 20, 35, 1,  70, 20,  30,  20, 110, true, 40, 0, -0.3f, 0 },
        { "Dark & Distorted",    0,  45, 35, 45, 60, 1,  75, 30,  40,  10, 120, true, 55, 0, -0.3f, 0 },
        { "808 Heavy Bus",       0,  70, 40, 60, 45, 0,  60, 15,  30,   0, 100, true, 35, 0, -0.3f, 0 },
        { "Phone Speaker 808",   0,  40, 35, 85, 30, 0,  50, 25,  25,  15, 110, true, 45, 0, -0.3f, 0 },
        { "Smashed Master",      0,  35, 25, 30, 35, 1,  50, 45,  55,  30, 115, true, 80, 1, -0.1f, 0 },
        { "Lo-Fi Crunch",        0,  30, 10, 35, 80, 2,  45, 10,  45,   0,  90, true, 50, 0, -0.3f, 0 },
        { "Rage Distortion",     0,  55, 30, 65, 90, 2,  85, 35,  50,  35, 140, true, 70, 1, -0.3f, 0 },
        { "Hard Clip Bounce",    0,  45, 30, 40, 25, 1,  40, 40,  20,  20, 110, true, 75, 1, -0.1f, 0 },
        { "Clean Glue",          0,  20, 20,  0, 10, 0,  30, 25,  35,  25, 110, true, 20, 0, -0.3f, 0 },
        { "Mix Bus (gentle)",   -3,  25, 20, 10, 25, 0,  50, 15,  20,  15, 105, true,  0, 0, -1.0f, 0 },
        { "One Knob Start",      0,  30, 25, 15, 20, 1,  50, 15,  25,  15, 110, true, 30, 0, -0.3f, 0, 40, 40 },
    };
    constexpr int numPresets = (int) (sizeof (presets) / sizeof (presets[0]));

    inline float dbToGain (float db) noexcept { return std::exp (db * 0.11512925f); }
    inline float gainToDb (float g) noexcept  { return 8.6858896f * std::log (std::max (g, 1.0e-9f)); }

    // Soft-knee clipper that never exceeds +-1.
    inline float softClip (float u) noexcept
    {
        constexpr float t = 0.8f;
        const float a = std::abs (u);
        if (a <= t) return u;
        const float y = t + (1.0f - t) * std::tanh ((a - t) / (1.0f - t));
        return std::copysign (y, u);
    }
}

//==============================================================================
void LoudnessMeter::prepare (double sampleRate)
{
    for (int ch = 0; ch < 2; ++ch)
    {
        // K-weighting (BS.1770): high shelf ~+4 dB at 1.68 kHz, then a 38 Hz high-pass
        shelf[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makeHighShelf (sampleRate, 1681.97f, 0.7071f, dbToGain (4.0f));
        hpf[ch].coefficients   = juce::dsp::IIR::Coefficients<float>::makeHighPass (sampleRate, 38.135f, 0.5003f);
    }
    blockLen = std::max (1, (int) (sampleRate * 0.1)); // 100 ms blocks, 30 of them = 3 s window
    reset();
}

void LoudnessMeter::reset()
{
    for (int ch = 0; ch < 2; ++ch) { shelf[ch].reset(); hpf[ch].reset(); }
    blockSum = 0.0; blockCount = 0; ring.fill (0.0); ringPos = 0; filled = 0;
    lufs.store (-70.0f);
}

void LoudnessMeter::push (float l, float r) noexcept
{
    const float kl = hpf[0].processSample (shelf[0].processSample (l));
    const float kr = hpf[1].processSample (shelf[1].processSample (r));
    blockSum += (double) kl * kl + (double) kr * kr;

    if (++blockCount >= blockLen)
    {
        ring[(size_t) ringPos] = blockSum / blockLen;
        ringPos = (ringPos + 1) % (int) ring.size();
        filled = std::min (filled + 1, (int) ring.size());
        blockSum = 0.0; blockCount = 0;

        double mean = 0.0;
        for (int i = 0; i < filled; ++i) mean += ring[(size_t) i];
        mean /= filled;
        lufs.store (mean > 1.0e-10 ? (float) (-0.691 + 10.0 * std::log10 (mean)) : -70.0f);
    }
}

//==============================================================================
GritBusProcessor::GritBusProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    pInput    = apvts.getRawParameterValue ("input");
    pSub      = apvts.getRawParameterValue ("sub");
    pMud      = apvts.getRawParameterValue ("mud");
    pBass     = apvts.getRawParameterValue ("bassdrive");
    pDrive    = apvts.getRawParameterValue ("drive");
    pMode     = apvts.getRawParameterValue ("mode");
    pMix      = apvts.getRawParameterValue ("mix");
    pPunch    = apvts.getRawParameterValue ("punch");
    pGlue     = apvts.getRawParameterValue ("glue");
    pAir      = apvts.getRawParameterValue ("air");
    pWidth    = apvts.getRawParameterValue ("width");
    pMonoBass = apvts.getRawParameterValue ("monobass");
    pClip     = apvts.getRawParameterValue ("clip");
    pCeiling  = apvts.getRawParameterValue ("ceiling");
    pOutput   = apvts.getRawParameterValue ("output");
    pClipStyle = apvts.getRawParameterValue ("clipstyle");
    pThump     = apvts.getRawParameterValue ("thump");
    pDirt      = apvts.getRawParameterValue ("dirt");
    setCurrentProgram (0);
}

juce::AudioProcessorValueTreeState::ParameterLayout GritBusProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto pct = [] (const char* id, const char* name, float def, float max = 100.0f)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                   NormalisableRange<float> (0.0f, max, 0.1f), def,
                   AudioParameterFloatAttributes().withLabel ("%"));
    };
    auto db = [] (const char* id, const char* name, float lo, float hi, float def)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                   NormalisableRange<float> (lo, hi, 0.1f), def,
                   AudioParameterFloatAttributes().withLabel ("dB"));
    };

    p.push_back (db  ("input",     "Input",   -12.0f, 12.0f, 0.0f));
    p.push_back (pct ("sub",       "Sub",     30.0f));
    p.push_back (pct ("mud",       "Mud Cut", 25.0f));
    p.push_back (pct ("bassdrive", "808 Drive", 20.0f));
    p.push_back (pct ("drive",     "Drive",   35.0f));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Drive Mode",
                                                         StringArray { "Warm", "Grit", "Crush" }, 1));
    p.push_back (pct ("mix",       "Drive Mix", 70.0f));
    p.push_back (pct ("punch",     "Punch",   20.0f));
    p.push_back (pct ("glue",      "Glue",    30.0f));
    p.push_back (pct ("air",       "Air",     20.0f));
    p.push_back (pct ("width",     "Width",   110.0f, 200.0f));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "monobass", 1 }, "Mono Bass", true));
    p.push_back (pct ("clip",      "Clip",    40.0f));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "clipstyle", 1 }, "Clip Style",
                                                         StringArray { "Soft", "Hard" }, 0));
    p.push_back (db  ("ceiling",   "Ceiling", -6.0f, 0.0f, -0.3f));
    p.push_back (db  ("output",    "Output",  -12.0f, 12.0f, 0.0f));
    p.push_back (pct ("thump", "THUMP (macro)", 0.0f));
    p.push_back (pct ("dirt",  "DIRT (macro)",  0.0f));
    return { p.begin(), p.end() };
}

bool GritBusProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void GritBusProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    const auto numCh = (juce::uint32) std::max (1, getTotalNumOutputChannels());

    satOS  = std::make_unique<juce::dsp::Oversampling<float>> (numCh, 2,
                 juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    clipOS = std::make_unique<juce::dsp::Oversampling<float>> (numCh, 2,
                 juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    satOS->initProcessing ((size_t) samplesPerBlock);
    clipOS->initProcessing ((size_t) samplesPerBlock);

    latency = (int) std::round (satOS->getLatencyInSamples() + clipOS->getLatencyInSamples());
    setLatencySamples (latency);

    dryDelayBuf.setSize ((int) numCh, latency + 1);
    dryDelayBuf.clear();
    dryWritePos = 0;
    dryBlock.setSize ((int) numCh, samplesPerBlock);

    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock, numCh };
    crossover.prepare (spec);
    crossover.setCutoffFrequency (120.0f);
    crossover.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);

    const double osRate = sampleRate * 4.0;
    juce::dsp::ProcessSpec osSpec { osRate, (juce::uint32) samplesPerBlock * 4, numCh };
    bassSplit.prepare (osSpec);
    bassSplit.setCutoffFrequency (150.0f);
    bassSplit.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
    dirtSplit.prepare (osSpec);
    dirtSplit.setCutoffFrequency (120.0f);
    dirtSplit.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
    thumpSplit.prepare (spec);
    thumpSplit.setCutoffFrequency (130.0f);
    thumpSplit.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
    thumpFastL = thumpSlowL = thumpFast = thumpSlow = 0.0f;

    for (int ch = 0; ch < 2; ++ch)
    {
        lowCut[ch].coefficients   = Coeffs::makeHighPass (sampleRate, 25.0f, 0.5412f);
        lowCut2[ch].coefficients  = Coeffs::makeHighPass (sampleRate, 25.0f, 1.3066f);
        subShelf[ch].coefficients = Coeffs::makeLowShelf (sampleRate, 60.0f, 0.7f, 1.0f);
        mudBell[ch].coefficients  = Coeffs::makePeakFilter (sampleRate, 280.0f, 1.0f, 1.0f);
        airShelf[ch].coefficients = Coeffs::makeHighShelf (sampleRate, 9000.0f, 0.7f, 1.0f);
        bassFizzLP[ch].coefficients = Coeffs::makeLowPass (osRate, 2800.0f, 0.6f);
        scHpf[ch].coefficients    = Coeffs::makeHighPass (sampleRate, 90.0f, 0.7071f);
        // "Phone speaker" listen: tiny speaker = no lows below ~400 Hz, honky upper mids, rolled-off top
        phoneHp[ch].coefficients   = Coeffs::makeHighPass (sampleRate, 400.0f, 0.7071f);
        phoneHp2[ch].coefficients  = Coeffs::makeHighPass (sampleRate, 400.0f, 0.7071f);
        phonePeak[ch].coefficients = Coeffs::makePeakFilter (sampleRate, 2500.0f, 0.8f, dbToGain (5.0f));
        phoneLp[ch].coefficients   = Coeffs::makeLowPass (sampleRate, std::min (8000.0, sampleRate * 0.45), 0.7071f);
        subSoloLp[ch].coefficients  = Coeffs::makeLowPass (sampleRate, 150.0f, 0.7071f);
        subSoloLp2[ch].coefficients = Coeffs::makeLowPass (sampleRate, 150.0f, 0.7071f);
        // DIRT: boost the bite region before distorting, undo it after, then shave the fizz
        dirtPre[ch].coefficients  = Coeffs::makePeakFilter (osRate, 1200.0f, 0.7f, dbToGain (8.0f));
        dirtPost[ch].coefficients = Coeffs::makePeakFilter (osRate, 1200.0f, 0.7f, dbToGain (-8.0f));
        dirtLP[ch].coefficients   = Coeffs::makeLowPass (osRate, 7500.0f, 0.7071f);
        for (auto* f : { &dirtPre[ch], &dirtPost[ch], &dirtLP[ch] }) f->reset();
        for (auto* f : { &lowCut[ch], &lowCut2[ch], &subShelf[ch], &mudBell[ch], &airShelf[ch], &bassFizzLP[ch], &scHpf[ch],
                         &phoneHp[ch], &phoneHp2[ch], &phonePeak[ch], &phoneLp[ch], &subSoloLp[ch], &subSoloLp2[ch] })
            f->reset();
        dcState[ch] = dcPrevIn[ch] = 0.0f;
    }
    compEnvDb = 0.0f;
    corrLR = corrLL = corrRR = 0.0f;
    punchFast = punchSlow = 0.0f;

    loudIn.prepare (sampleRate);
    loudOut.prepare (sampleRate);

    for (auto* s : { &inGain, &outGain, &driveGain, &mixAmt, &clipGain, &ceilingLin, &widthAmt, &bassGain, &bassAmt, &wetAmt })
        s->reset (sampleRate, 0.03);
    for (auto* s : { &subPct, &mudPct, &airPct, &thumpAmt, &dirtAmt })
        s->reset (sampleRate, 0.05);
    thumpAmt.setCurrentAndTargetValue (pThump->load() * 0.01f);
    dirtAmt.setCurrentAndTargetValue (pDirt->load() * 0.01f);
    subPct.setCurrentAndTargetValue (pSub->load());
    mudPct.setCurrentAndTargetValue (pMud->load());
    airPct.setCurrentAndTargetValue (pAir->load());
    matchGain.reset (sampleRate, 0.3);

    inGain.setCurrentAndTargetValue (dbToGain (pInput->load()));
    outGain.setCurrentAndTargetValue (dbToGain (pOutput->load()));
    driveGain.setCurrentAndTargetValue (dbToGain (pDrive->load() * 0.3f));
    mixAmt.setCurrentAndTargetValue (pMix->load() * 0.01f);
    clipGain.setCurrentAndTargetValue (dbToGain (pClip->load() * 0.12f + pThump->load() * 0.03f));
    ceilingLin.setCurrentAndTargetValue (dbToGain (pCeiling->load()));
    widthAmt.setCurrentAndTargetValue (pWidth->load() * 0.01f);
    bassGain.setCurrentAndTargetValue (dbToGain (pBass->load() * 0.24f));
    bassAmt.setCurrentAndTargetValue (std::min (1.0f, pBass->load() / 40.0f));
    wetAmt.setCurrentAndTargetValue (compareOn.load() ? 0.0f : 1.0f);
    matchGain.setCurrentAndTargetValue (1.0f);

    updateFilters (subPct.getCurrentValue(), mudPct.getCurrentValue(), airPct.getCurrentValue());
}

void GritBusProcessor::updateFilters (float sub, float mud, float air)
{
    using AC = juce::dsp::IIR::ArrayCoefficients<float>;
    const auto cs = AC::makeLowShelf   (sr, 60.0f,   0.7f, dbToGain (sub * 0.09f));  // up to +9 dB
    const auto cm = AC::makePeakFilter (sr, 280.0f,  1.0f, dbToGain (-mud * 0.06f)); // up to -6 dB
    const auto ca = AC::makeHighShelf  (sr, 9000.0f, 0.7f, dbToGain (air * 0.06f));  // up to +6 dB
    for (int ch = 0; ch < 2; ++ch)
    {
        *subShelf[ch].coefficients = cs;
        *mudBell[ch].coefficients  = cm;
        *airShelf[ch].coefficients = ca;
    }
}

float GritBusProcessor::saturate (float x, int mode) noexcept
{
    switch (mode)
    {
        case 0:  return std::tanh (x);                                          // Warm: smooth, tape-ish
        case 1:  return x >= 0.0f ? std::tanh (x) : std::tanh (1.6f * x) / 1.6f; // Grit: asymmetric, adds even harmonics
        default: return x / std::pow (1.0f + x * x * x * x, 0.25f);             // Crush: hard-knee, aggressive
    }
}

void GritBusProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = std::min (buffer.getNumChannels(), 2);
    const int n = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, n);
    if (n == 0 || numCh == 0) return;

    if (dryBlock.getNumSamples() < n)
        dryBlock.setSize (dryBlock.getNumChannels(), n, false, false, true);

    subPct.setTargetValue (pSub->load());
    mudPct.setTargetValue (pMud->load());
    airPct.setTargetValue (pAir->load());
    inGain.setTargetValue (dbToGain (pInput->load()));
    outGain.setTargetValue (dbToGain (pOutput->load()));
    driveGain.setTargetValue (dbToGain (pDrive->load() * 0.3f)); // up to +30 dB into the saturator
    mixAmt.setTargetValue (pMix->load() * 0.01f);
    clipGain.setTargetValue (dbToGain (pClip->load() * 0.12f + pThump->load() * 0.03f)); // up to +12 dB (+3 more from THUMP)
    thumpAmt.setTargetValue (pThump->load() * 0.01f);
    dirtAmt.setTargetValue (pDirt->load() * 0.01f);
    ceilingLin.setTargetValue (dbToGain (pCeiling->load()));
    widthAmt.setTargetValue (pWidth->load() * 0.01f);
    bassGain.setTargetValue (dbToGain (pBass->load() * 0.24f));  // up to +24 dB into the 808 saturator
    bassAmt.setTargetValue (std::min (1.0f, pBass->load() / 40.0f));
    wetAmt.setTargetValue (compareOn.load() ? 0.0f : 1.0f);
    const int mode = (int) pMode->load();
    const bool monoBass = pMonoBass->load() > 0.5f;
    const bool match = matchOn.load();
    const bool hardClip = pClipStyle->load() > 0.5f;
    const int listen = listenMode.load();

    // ---- 0. Input loudness + latency-aligned dry copy (for Compare) ----
    {
        const int len = dryDelayBuf.getNumSamples();
        for (int i = 0; i < n; ++i)
        {
            const float l = buffer.getSample (0, i);
            const float r = numCh > 1 ? buffer.getSample (1, i) : 0.0f;
            loudIn.push (l, r);
            for (int ch = 0; ch < numCh; ++ch)
            {
                dryDelayBuf.setSample (ch, dryWritePos, buffer.getSample (ch, i));
                dryBlock.setSample (ch, i, dryDelayBuf.getSample (ch, (dryWritePos + 1) % len));
            }
            dryWritePos = (dryWritePos + 1) % len;
        }
    }

    // ---- 1. Input gain + tone shaping (low cut, sub, mud) ----
    // Sub/Mud/Air glide and their filters are recalculated every 16 samples, so automating them doesn't zipper.
    const bool eqMoving = subPct.isSmoothing() || mudPct.isSmoothing() || airPct.isSmoothing();
    if (! eqMoving)
        updateFilters (subPct.getTargetValue(), mudPct.getTargetValue(), airPct.getTargetValue());
    for (int i = 0; i < n; ++i)
    {
        if (eqMoving && (i & 15) == 0)
        {
            const int step = std::min (16, n - i);
            updateFilters (subPct.skip (step), mudPct.skip (step), airPct.skip (step));
        }
        const float g = inGain.getNextValue();
        for (int ch = 0; ch < numCh; ++ch)
        {
            float x = buffer.getSample (ch, i) * g;
            x = lowCut[ch].processSample (x);
            x = lowCut2[ch].processSample (x);
            x = subShelf[ch].processSample (x);
            x = mudBell[ch].processSample (x);
            buffer.setSample (ch, i, x);
        }
    }

    // ---- 2. 808 Drive + Drive (4x oversampled; parallel blends at the high rate stay phase-aligned) ----
    {
        juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) numCh, (size_t) n);
        auto up = satOS->processSamplesUp (block);
        const int upN = (int) up.getNumSamples();
        const int factor = std::max (1, upN / n);
        float g = driveGain.getCurrentValue(), m = mixAmt.getCurrentValue(), comp = 1.0f;
        float bg = bassGain.getCurrentValue(), ba = bassAmt.getCurrentValue(), bcomp = 1.0f;
        // DIRT macro state
        const bool dirtActive = dirtAmt.isSmoothing() || dirtAmt.getTargetValue() > 0.0f;
        float dMix = 0.0f, dg = 1.0f, dcomp = 1.0f, dlcomp = 1.0f;
        float dirtAct = 0.0f;
        for (int i = 0; i < upN; ++i)
        {
            if (i % factor == 0) // advance smoothers once per base-rate sample
            {
                g = driveGain.getNextValue();
                m = mixAmt.getNextValue();
                bg = bassGain.getNextValue();
                ba = bassAmt.getNextValue();
                // loudness compensation: a -12 dBFS signal comes out at roughly the same level
                comp  = 0.25f / std::max (saturate (g * 0.25f, mode), 1.0e-6f);
                bcomp = 0.25f / std::max (saturate (bg * 0.25f, 1), 1.0e-6f);
                if (dirtActive)
                {
                    const float da = dirtAmt.getNextValue();
                    dMix = std::min (1.0f, da * 1.4f);          // fully wet by ~70%...
                    dg = dbToGain (6.0f + 24.0f * da);           // ...while the drive keeps climbing to +30 dB
                    dcomp  = 0.25f / std::max (saturate (dg * 0.25f, 1), 1.0e-6f);
                    dlcomp = 0.25f / std::max (std::tanh (dg * 0.7f * 0.25f), 1.0e-6f);
                }
            }
            for (int ch = 0; ch < numCh; ++ch)
            {
                auto* d = up.getChannelPointer ((size_t) ch);
                float x = d[i];

                // 808 Drive: saturate only the low band, so the 808 grows harmonics that
                // read on phones/laptops, then tame the fizz with a low-pass.
                float lo, hi;
                bassSplit.processSample (ch, x, lo, hi);
                float bassSat = bassFizzLP[ch].processSample (saturate (lo * bg, 1) * bcomp);
                x = hi + lo * (1.0f - ba) + bassSat * ba;

                // Main drive (full band, parallel)
                float y = x * (1.0f - m) + saturate (x * g, mode) * comp * m;

                // DIRT macro: low end gets a rounded growl, everything above gets pre-emphasised
                // asymmetric bite (so it cuts through) that is de-emphasised and de-fizzed afterwards.
                if (dirtActive)
                {
                    float dlo, dhi;
                    dirtSplit.processSample (ch, y, dlo, dhi);
                    const float lowW = std::tanh (dlo * dg * 0.7f) * dlcomp;
                    float hiW = saturate (dirtPre[ch].processSample (dhi) * dg, 1) * dcomp;
                    hiW = dirtLP[ch].processSample (dirtPost[ch].processSample (hiW));
                    const float wet = lowW + hiW;
                    const float clean = dlo + dhi; // same phase as the wet path, so the blend never cancels
                    dirtAct = std::max (dirtAct, std::abs (wet - clean) * dMix);
                    y = clean * (1.0f - dMix) + wet * dMix;
                }
                d[i] = y;
            }
        }
        satOS->processSamplesDown (block);
        meterDirtActivity.store (dirtAct);
    }
    // DC blocker (asymmetric saturation creates DC offset)
    for (int ch = 0; ch < numCh; ++ch)
    {
        auto* d = buffer.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
        {
            const float y = d[i] - dcPrevIn[ch] + 0.9995f * dcState[ch];
            dcPrevIn[ch] = d[i]; dcState[ch] = y; d[i] = y;
        }
    }

    // ---- 3. Punch: restore the attack that distortion squashes ----
    const float punch = pPunch->load() * 0.01f;
    float maxPunch = 0.0f;
    if (punch > 0.0f)
    {
        const float fa = std::exp (-1.0f / (0.0005f * (float) sr)), fr = std::exp (-1.0f / (0.030f * (float) sr));
        const float sa = std::exp (-1.0f / (0.025f * (float) sr)), srl = std::exp (-1.0f / (0.250f * (float) sr));
        for (int i = 0; i < n; ++i)
        {
            float lvl = 0.0f;
            for (int ch = 0; ch < numCh; ++ch) lvl += std::abs (buffer.getSample (ch, i));
            lvl /= (float) numCh;
            punchFast = lvl + (lvl > punchFast ? fa : fr) * (punchFast - lvl);
            punchSlow = lvl + (lvl > punchSlow ? sa : srl) * (punchSlow - lvl);
            const float boostDb = juce::jlimit (0.0f, 12.0f, gainToDb ((punchFast + 1.0e-6f) / (punchSlow + 1.0e-6f))) * punch * 0.75f;
            maxPunch = std::max (maxPunch, boostDb);
            const float gg = dbToGain (boostDb);
            for (int ch = 0; ch < numCh; ++ch) buffer.setSample (ch, i, buffer.getSample (ch, i) * gg);
        }
    }
    meterPunchDb.store (maxPunch);

    // ---- 4. Glue compressor (stereo-linked, soft knee, 90 Hz sidechain HPF so 808s don't pump it) ----
    const float glue = pGlue->load() * 0.01f;
    float maxGr = 0.0f;
    if (glue > 0.0f)
    {
        const float threshold = -24.0f * glue;     // 0 .. -24 dB
        const float ratio = 2.0f + 4.0f * glue;    // 2:1 .. 6:1
        const float knee = 6.0f;
        const float makeup = dbToGain (-threshold * (1.0f - 1.0f / ratio) * 0.5f);
        const float att = std::exp (-1.0f / (0.015f * (float) sr)); // 15 ms keeps the kick's front edge
        const float rel = std::exp (-1.0f / (0.120f * (float) sr));
        for (int i = 0; i < n; ++i)
        {
            float peak = 0.0f;
            for (int ch = 0; ch < numCh; ++ch)
                peak = std::max (peak, std::abs (scHpf[ch].processSample (buffer.getSample (ch, i))));
            const float over = gainToDb (peak) - threshold;
            float grTarget = 0.0f;
            if (over > knee * 0.5f)       grTarget = over * (1.0f - 1.0f / ratio);
            else if (over > -knee * 0.5f) grTarget = (1.0f - 1.0f / ratio) * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);
            const float coeff = grTarget > compEnvDb ? att : rel;
            compEnvDb = grTarget + coeff * (compEnvDb - grTarget);
            maxGr = std::max (maxGr, compEnvDb);
            const float g = dbToGain (-compEnvDb) * makeup;
            for (int ch = 0; ch < numCh; ++ch) buffer.setSample (ch, i, buffer.getSample (ch, i) * g);
        }
    }
    else compEnvDb = 0.0f;
    meterGainReductionDb.store (maxGr);

    // ---- 4b. THUMP macro: transient-shaped low end (kick/808 hit) + overall punch (+ more clipper drive, set above) ----
    float maxThump = 0.0f;
    if (thumpAmt.isSmoothing() || thumpAmt.getTargetValue() > 0.0f)
    {
        const float fA = std::exp (-1.0f / (0.001f * (float) sr)), fR = std::exp (-1.0f / (0.040f * (float) sr));
        const float sA = std::exp (-1.0f / (0.030f * (float) sr)), sR = std::exp (-1.0f / (0.300f * (float) sr));
        for (int i = 0; i < n; ++i)
        {
            const float ta = thumpAmt.getNextValue();
            float lo[2] {}, hi[2] {};
            float lowLvl = 0.0f, fullLvl = 0.0f;
            for (int ch = 0; ch < numCh; ++ch)
            {
                const float x = buffer.getSample (ch, i);
                thumpSplit.processSample (ch, x, lo[ch], hi[ch]);
                lowLvl += std::abs (lo[ch]);
                fullLvl += std::abs (x);
            }
            lowLvl /= (float) numCh; fullLvl /= (float) numCh;
            thumpFastL = lowLvl + (lowLvl > thumpFastL ? fA : fR) * (thumpFastL - lowLvl);
            thumpSlowL = lowLvl + (lowLvl > thumpSlowL ? sA : sR) * (thumpSlowL - lowLvl);
            thumpFast  = fullLvl + (fullLvl > thumpFast ? fA : fR) * (thumpFast - fullLvl);
            thumpSlow  = fullLvl + (fullLvl > thumpSlow ? sA : sR) * (thumpSlow - fullLvl);

            const float lowHitDb  = juce::jlimit (0.0f, 12.0f, gainToDb ((thumpFastL + 1e-6f) / (thumpSlowL + 1e-6f)));
            const float fullHitDb = juce::jlimit (0.0f, 12.0f, gainToDb ((thumpFast + 1e-6f) / (thumpSlow + 1e-6f)));
            // hits get pushed up, the space between hits (808 sustain) gets pulled down a little:
            // that contrast survives the clipper, a plain boost wouldn't
            const float lowDb  = ta * (2.2f * lowHitDb - 4.0f);
            const float fullDb = ta * (1.1f * fullHitDb - 2.0f);
            maxThump = std::max (maxThump, lowDb + fullDb);
            const float gl = dbToGain (lowDb), gf = dbToGain (fullDb);
            // fade the band-split path in over the first few % so switching on from 0 never clicks
            const float c = std::min (1.0f, ta * 20.0f);
            for (int ch = 0; ch < numCh; ++ch)
            {
                const float dry = buffer.getSample (ch, i);
                const float wet = (hi[ch] + lo[ch] * gl) * gf;
                buffer.setSample (ch, i, dry * (1.0f - c) + wet * c);
            }
        }
    }
    meterThumpDb.store (maxThump);

    // ---- 5. Air + width / mono bass ----
    for (int i = 0; i < n; ++i)
    {
        const float w = widthAmt.getNextValue();
        for (int ch = 0; ch < numCh; ++ch)
            buffer.setSample (ch, i, airShelf[ch].processSample (buffer.getSample (ch, i)));

        if (numCh == 2)
        {
            float l = buffer.getSample (0, i), r = buffer.getSample (1, i);
            if (monoBass)
            {
                float lLo, lHi, rLo, rHi;
                crossover.processSample (0, l, lLo, lHi);
                crossover.processSample (1, r, rLo, rHi);
                const float lo = 0.5f * (lLo + rLo);
                const float mid = 0.5f * (lHi + rHi), side = 0.5f * (lHi - rHi) * w;
                l = lo + mid + side;
                r = lo + mid - side;
            }
            else
            {
                const float mid = 0.5f * (l + r), side = 0.5f * (l - r) * w;
                l = mid + side; r = mid - side;
            }
            buffer.setSample (0, i, l);
            buffer.setSample (1, i, r);
        }
    }

    // ---- 6. Clipper (4x oversampled) ----
    float clipPeak = 0.0f;
    {
        juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) numCh, (size_t) n);
        auto up = clipOS->processSamplesUp (block);
        const int upN = (int) up.getNumSamples();
        const int factor = std::max (1, upN / n);
        float g = clipGain.getCurrentValue(), c = ceilingLin.getCurrentValue();
        for (int i = 0; i < upN; ++i)
        {
            if (i % factor == 0) { g = clipGain.getNextValue(); c = ceilingLin.getNextValue(); }
            for (int ch = 0; ch < numCh; ++ch)
            {
                auto* d = up.getChannelPointer ((size_t) ch);
                const float x = d[i] * g / c;
                clipPeak = std::max (clipPeak, std::abs (x));
                d[i] = (hardClip ? juce::jlimit (-1.0f, 1.0f, x) : softClip (x)) * c;
            }
        }
        clipOS->processSamplesDown (block);
    }
    meterClipDb.store (std::max (0.0f, gainToDb (clipPeak) - (hardClip ? 0.0f : gainToDb (0.8f))));

    // ---- 7. Output trim, safety ceiling, loudness, Match, Compare ----
    const float ceil = std::min (ceilingLin.getCurrentValue(), ceilingLin.getTargetValue()); // never overshoot during a glide
    if (match)
    {
        const float li = loudIn.lufs.load(), lo = loudOut.lufs.load();
        const float mDb = (li > -60.0f && lo > -60.0f) ? juce::jlimit (-24.0f, 6.0f, li - lo) : 0.0f;
        matchGain.setTargetValue (dbToGain (mDb));
    }
    else matchGain.setTargetValue (1.0f);
    meterMatchDb.store (gainToDb (matchGain.getTargetValue()));

    float pk[2] { 0.0f, 0.0f };
    const float corrCoeff = 1.0f - std::exp (-1.0f / (0.3f * (float) sr));
    const int startIdx = analyzerFifo.getFreeSpace() >= n ? 0 : -1;
    int s1, z1, s2, z2;
    if (startIdx == 0) analyzerFifo.prepareToWrite (n, s1, z1, s2, z2);

    for (int i = 0; i < n; ++i)
    {
        const float g = outGain.getNextValue();
        const float mg = matchGain.getNextValue();
        const float wet = wetAmt.getNextValue();
        float out[2] {};
        for (int ch = 0; ch < numCh; ++ch)
        {
            float x = juce::jlimit (-ceil, ceil, buffer.getSample (ch, i)) * g; // catches downsampling overshoot
            if (! std::isfinite (x)) x = 0.0f;
            out[ch] = x;
        }
        loudOut.push (out[0], numCh > 1 ? out[1] : 0.0f); // the real (un-matched) output loudness
        float y[2] {};
        for (int ch = 0; ch < numCh; ++ch)
            y[ch] = out[ch] * mg * wet + dryBlock.getSample (ch, i) * (1.0f - wet);

        // phase correlation of what we're sending out (~300 ms window)
        if (numCh == 2)
        {
            corrLR += corrCoeff * (y[0] * y[1] - corrLR);
            corrLL += corrCoeff * (y[0] * y[0] - corrLL);
            corrRR += corrCoeff * (y[1] * y[1] - corrRR);
        }

        if (listen != listenStereo)
        {
            float m = numCh > 1 ? 0.5f * (y[0] + y[1]) : y[0];
            if (listen == listenPhone)
                m = 0.6f * phoneLp[0].processSample (phonePeak[0].processSample (phoneHp2[0].processSample (phoneHp[0].processSample (m))));
            else if (listen == listenSub)
                m = 0.8f * subSoloLp2[0].processSample (subSoloLp[0].processSample (m));
            y[0] = y[1] = juce::jlimit (-1.0f, 1.0f, m);
        }

        for (int ch = 0; ch < numCh; ++ch)
        {
            pk[ch] = std::max (pk[ch], std::abs (y[ch]));
            buffer.setSample (ch, i, y[ch]);
        }
        if (startIdx == 0)
        {
            const float mono = numCh > 1 ? 0.5f * (buffer.getSample (0, i) + buffer.getSample (1, i)) : buffer.getSample (0, i);
            if (i < z1) analyzerData[(size_t) (s1 + i)] = mono;
            else        analyzerData[(size_t) (s2 + i - z1)] = mono;
        }
    }
    if (startIdx == 0) analyzerFifo.finishedWrite (n);

    meterCorrelation.store (corrLL * corrRR > 1.0e-12f ? juce::jlimit (-1.0f, 1.0f, corrLR / std::sqrt (corrLL * corrRR)) : 1.0f);
    meterOutL.store (std::max (pk[0], meterOutL.load() * 0.85f));
    meterOutR.store (std::max (numCh > 1 ? pk[1] : pk[0], meterOutR.load() * 0.85f));
}

int GritBusProcessor::getNumPrograms() { return numPresets; }
int GritBusProcessor::getNumFactoryPresets() const { return numPresets; }

const juce::String GritBusProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, numPresets) ? presets[index].name : "";
}

void GritBusProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, numPresets)) return;
    currentProgram = index;
    const auto& p = presets[index];
    auto set = [this] (const char* id, float v)
    {
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (v));
    };
    set ("input", p.input);   set ("sub", p.sub);       set ("mud", p.mud);
    set ("bassdrive", p.bass);
    set ("drive", p.drive);   set ("mode", (float) p.mode);
    set ("mix", p.mix);       set ("punch", p.punch);   set ("glue", p.glue);   set ("air", p.air);
    set ("width", p.width);   set ("monobass", p.monoBass ? 1.0f : 0.0f);
    set ("clip", p.clip);     set ("clipstyle", (float) p.clipStyle);
    set ("ceiling", p.ceiling); set ("output", p.output);
    set ("thump", p.thump);   set ("dirt", p.dirt);
    userPresetName.clear();
    snapshotPreset();
}

void GritBusProcessor::snapshotPreset()
{
    presetSnapshot.clear();
    for (auto* prm : getParameters())
        presetSnapshot.push_back (prm->getValue());
}

bool GritBusProcessor::isPresetModified() const
{
    const auto& params = getParameters();
    if (presetSnapshot.size() != (size_t) params.size()) return false;
    for (int i = 0; i < params.size(); ++i)
        if (std::abs (params[i]->getValue() - presetSnapshot[(size_t) i]) > 1.0e-4f) return true;
    return false;
}

juce::File GritBusProcessor::getUserPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("Grit Bus").getChildFile ("Presets");
}

juce::StringArray GritBusProcessor::getUserPresetNames() const
{
    juce::StringArray names;
    for (auto& f : getUserPresetFolder().findChildFiles (juce::File::findFiles, false, "*.gritpreset"))
        names.add (f.getFileNameWithoutExtension());
    names.sortNatural();
    return names;
}

bool GritBusProcessor::saveUserPreset (const juce::String& rawName)
{
    const auto name = juce::File::createLegalFileName (rawName.trim());
    if (name.isEmpty()) return false;
    auto folder = getUserPresetFolder();
    if (! folder.createDirectory()) return false;
    auto xml = apvts.copyState().createXml();
    if (xml == nullptr) return false;
    xml->setAttribute ("presetName", name);
    if (! xml->writeTo (folder.getChildFile (name + ".gritpreset"))) return false;
    userPresetName = name;
    snapshotPreset();
    return true;
}

bool GritBusProcessor::loadUserPreset (const juce::String& name)
{
    auto file = getUserPresetFolder().getChildFile (name + ".gritpreset");
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return false;
    // set every parameter through the host-notifying path so automation/undo in the DAW sees it
    auto tree = juce::ValueTree::fromXml (*xml);
    for (auto* prm : getParameters())
        if (auto* withId = dynamic_cast<juce::RangedAudioParameter*> (prm))
        {
            auto child = tree.getChildWithProperty ("id", withId->getParameterID());
            // presets saved by older versions don't have newer params (e.g. the macros): use their defaults
            withId->setValueNotifyingHost (child.isValid() ? withId->convertTo0to1 ((float) child.getProperty ("value"))
                                                           : withId->getDefaultValue());
        }
    userPresetName = name;
    snapshotPreset();
    return true;
}

void GritBusProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    state.setProperty ("uiWidth", uiWidth.load(), nullptr);
    state.setProperty ("userPreset", userPresetName, nullptr);
    state.setProperty ("uiPage", uiPage.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void GritBusProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            currentProgram = state.getProperty ("program", 0);
            uiWidth.store ((int) state.getProperty ("uiWidth", 0));
            uiPage.store ((int) state.getProperty ("uiPage", 0));
            userPresetName = state.getProperty ("userPreset", "").toString();
            apvts.replaceState (state);
            snapshotPreset();
        }
}

juce::AudioProcessorEditor* GritBusProcessor::createEditor() { return new GritBusEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GritBusProcessor(); }

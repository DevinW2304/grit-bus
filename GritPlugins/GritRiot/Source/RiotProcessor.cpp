#include "RiotProcessor.h"
#include "RiotPresets.h"
#include "RiotEditor.h"

namespace
{
    inline float dbToGain (float db) noexcept { return std::exp (db * 0.11512925f); }
    inline float softClip (float u) noexcept // never exceeds +-1
    {
        constexpr float t = 0.85f;
        const float a = std::abs (u);
        if (a <= t) return u;
        return std::copysign (t + (1.0f - t) * std::tanh ((a - t) / (1.0f - t)), u);
    }
    inline int64_t floorDiv (int64_t a, int64_t b) noexcept { auto q = a / b; return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q; }
    inline int wrap (int64_t a, int n) noexcept { return (int) (a - floorDiv (a, n) * n); }

    // Distortion curve (tanh blended into a sine folder) and its integral, for alias-reduced (ADAA) shaping
    constexpr double foldK = 1.5707963267948966;
    inline double shape (double x, double fold)  { return (1.0 - fold) * std::tanh (x) + fold * std::sin (foldK * x); }
    inline double shapeI (double x, double fold)
    {
        const double a = std::abs (x);
        return (1.0 - fold) * (a + std::log1p (std::exp (-2.0 * a)) - 0.6931471805599453) - fold * std::cos (foldK * x) / foldK;
    }

    using P = GritRiotProcessor;
    using U = P::Unit;
    const char* const echoNames[] = { "1/16", "1/8", "1/8D", "1/4", "1/4D" };
    constexpr double echoBeats[]  = { 0.25, 0.5, 0.75, 1.0, 1.5 };

    const P::LaneSpec specs[P::numLanes] = {
        { "stutter", "STUTTER", "Repeats a tiny slice of the step. Taller step = more repeats.", 3,
          { { "RATE", 2, 16, 4, 1, U::times }, { "FADE", 0, 100, 0, 1, U::percent }, { "CLIMB", -12, 12, 0, 1, U::semitones } }, 100 },
        { "reverse", "REVERSE", "Plays what just happened backwards. Taller step = louder reverse.", 2,
          { { "SIZE", 1, 4, 2, 1, U::steps }, { "SWELL", 0, 100, 0, 1, U::percent }, {} }, 100 },
        { "tape", "TAPE STOP", "Slows down like a turntable switching off. Join several steps for a longer stop.", 2,
          { { "TIME", 10, 100, 100, 1, U::percent }, { "CURVE", 0, 100, 40, 1, U::percent }, {} }, 100 },
        { "half", "HALF-TIME", "Plays at half speed, an octave down, then snaps back in time. Join steps to hold it.", 2,
          { { "SPEED", 25, 75, 50, 1, U::percent }, { "LOOP", 1, 8, 8, 1, U::steps }, {} }, 100 },
        { "pitch", "PITCH", "Jumps the pitch, always landing on a whole semitone. Taller step = further.", 2,
          { { "SHIFT", -24, 24, -12, 1, U::semitones }, { "GLIDE", 0, 200, 0, 1, U::ms }, {} }, 100 },
        { "crush", "CRUSH", "Low bit depth and low sample rate, like an old sampler. Taller step = worse.", 2,
          { { "BITS", 2, 12, 6, 1, U::bits }, { "RATE", 1, 20, 8, 0.1f, U::kHz }, {} }, 100 },
        { "wreck", "WRECK", "Heavy distortion, held near the original loudness so you judge tone, not volume.", 3,
          { { "DRIVE", 0, 40, 20, 1, U::dB }, { "FOLD", 0, 100, 25, 1, U::percent }, { "TONE", 0, 100, 75, 1, U::percent } }, 100 },
        { "filter", "FILTER", "Left of centre muffles, right thins out. MOVE makes it sweep across joined steps.", 3,
          { { "SWEEP", -100, 100, -75, 1, U::plain }, { "RESO", 0, 100, 35, 1, U::percent }, { "MOVE", 0, 100, 0, 1, U::percent } }, 100 },
        { "gate", "GATE", "Chops the volume. Taller step = deeper cut.", 3,
          { { "CHOPS", 1, 8, 2, 1, U::times }, { "LENGTH", 5, 95, 50, 1, U::percent }, { "SMOOTH", 0, 100, 5, 1, U::percent } }, 100 },
        { "echo", "ECHO", "Throws only the lit steps into a delay. The tail rings on after the step ends.", 3,
          { { "TIME", 0, 4, 2, 1, U::note }, { "REPEAT", 0, 90, 45, 1, U::percent }, { "TONE", 0, 100, 45, 1, U::percent } }, 50 },
    };
    float charToStep (char c) { return c >= '1' && c <= '9' ? (float) (c - '0') / 9.0f : 0.0f; }
    juce::String knobId (int l, int k) { return juce::String (specs[l].id) + "_" + juce::String (k + 1); }
}

const GritRiotProcessor::LaneSpec& GritRiotProcessor::lane (int i) { return specs[juce::jlimit (0, numLanes - 1, i)]; }

juce::String GritRiotProcessor::knobText (const KnobSpec& s, float v)
{
    const juce::String n (juce::roundToInt (v));
    const juce::String sign (v > 0.5f ? "+" : "");
    switch (s.unit)
    {
        case Unit::percent:   return n + "%";
        case Unit::times:     return "x" + n;
        case Unit::steps:     return n + (juce::roundToInt (v) == 1 ? " step" : " steps");
        case Unit::semitones: return sign + n + " st";
        case Unit::ms:        return n + " ms";
        case Unit::bits:      return n + " bit";
        case Unit::kHz:       return juce::String (v, 1) + " kHz";
        case Unit::dB:        return n + " dB";
        case Unit::note:      return echoNames[juce::jlimit (0, 4, juce::roundToInt (v))];
        case Unit::plain:     break;
    }
    return sign + n;
}

const juce::StringArray& GritRiotProcessor::rateNames()
{
    static const juce::StringArray n { "1/4", "1/8", "1/16", "1/32", "1/8 T", "1/16 T" };
    return n;
}
double GritRiotProcessor::rateBeats (int i)
{
    static constexpr double b[] = { 1.0, 0.5, 0.25, 0.125, 1.0 / 3.0, 1.0 / 6.0 };
    return b[juce::jlimit (0, 5, i)];
}
const juce::StringArray& GritRiotProcessor::chainNames()
{
    static const juce::StringArray n { "Loop one", "A B", "A A A B", "A B C D" };
    return n;
}
int GritRiotProcessor::chainPattern (int chain, int64_t bar, int selected)
{
    switch (chain)
    {
        case 1:  return wrap (bar, 2);
        case 2:  return wrap (bar, 4) == 3 ? 1 : 0;
        case 3:  return wrap (bar, 4);
        default: return juce::jlimit (0, numPatterns - 1, selected);
    }
}

GritRiotProcessor::GritRiotProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "RIOT", createLayout())
{
    auto get = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };
    pPattern = get ("pattern"); pChain = get ("chain"); pFollow = get ("follow"); pRate = get ("rate"); pLength = get ("length"); pSwing = get ("swing");
    pMix = get ("mix"); pLow = get ("lowsafe"); pOutput = get ("output"); pSafe = get ("safe"); pChaos = get ("chaos");
    for (int l = 0; l < numLanes; ++l)
    {
        const juce::String id (specs[l].id);
        pOn[l] = get (id + "_on"); pLock[l] = get (id + "_lock"); pLaneMix[l] = get (id + "_mix");
        for (int k = 0; k < numKnobs; ++k) pK[l][k] = k < specs[l].knobs ? get (knobId (l, k)) : nullptr;
        order[(size_t) l].store (l);
    }
    for (auto& p : steps) for (auto& l : p) for (auto& s : l) s.store (0.0f);
    for (auto* w : { &waveIn, &waveOut }) for (auto& v : *w) v.store (0.0f);
    loadPreset (0);
    undoStack.clear();
}

juce::AudioProcessorValueTreeState::ParameterLayout GritRiotProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto knob = [&p] (const String& id, const String& name, const KnobSpec& s)
    {
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (s.lo, s.hi, s.step), s.def,
            AudioParameterFloatAttributes()
                .withStringFromValueFunction ([s] (float v, int) { return knobText (s, v); })
                .withValueFromStringFunction ([s] (const String& t)
                {
                    if (s.unit == Unit::note) for (int i = 0; i < 5; ++i) if (t.trim().equalsIgnoreCase (echoNames[i])) return (float) i;
                    return t.retainCharacters ("0123456789.-").getFloatValue();
                })));
    };
    auto choice = [&p] (const char* id, const char* name, const StringArray& c, int def)
    { p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, c, def)); };
    auto toggle = [&p] (const String& id, const String& name, bool def, bool automatable = true)
    { p.push_back (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def, AudioParameterBoolAttributes().withAutomatable (automatable))); };

    choice ("pattern", "Pattern", { "A", "B", "C", "D" }, 0);
    choice ("chain", "Chain", chainNames(), 0);
    toggle ("follow", "Follow", true, false);
    choice ("rate", "Step Rate", rateNames(), 2);
    p.push_back (std::make_unique<AudioParameterInt> (ParameterID { "length", 1 }, "Steps", 1, numSteps, numSteps));
    knob ("swing", "Swing", { "SWING", 0, 100, 0, 1, Unit::percent });
    knob ("mix", "Mix", { "MIX", 0, 100, 100, 1, Unit::percent });
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "lowsafe", 1 }, "Low Safe", NormalisableRange<float> (0, 300, 1), 120.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v < 30.0f ? String ("Off") : String (roundToInt (v)) + " Hz"; })
                                       .withValueFromStringFunction ([] (const String& t) { return t.retainCharacters ("0123456789.").getFloatValue(); })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-12, 6, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })
                                       .withValueFromStringFunction ([] (const String& t) { return t.retainCharacters ("0123456789.-").getFloatValue(); })));
    toggle ("safe", "Safe (no overs)", true);
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "chaos", 1 }, "Chaos (for Random)", NormalisableRange<float> (0, 100, 1), 45.0f,
        AudioParameterFloatAttributes().withAutomatable (false).withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + "%"; })));
    for (int l = 0; l < numLanes; ++l)
    {
        const auto& s = specs[l];
        const String id (s.id), n (s.name);
        toggle (id + "_on", n + " On", true);
        for (int k = 0; k < s.knobs; ++k) knob (knobId (l, k), n + " " + s.k[k].name, s.k[k]);
        knob (id + "_mix", n + " Mix", { "MIX", 0, 100, s.mix, 1, Unit::percent });
        toggle (id + "_lock", n + " Lock", false, false);
    }
    return { p.begin(), p.end() };
}

bool GritRiotProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void GritRiotProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    for (int i = 0; i < 4; ++i) rings[i].init ((int) (sr * 10.0) + 8); // longest look-back: slow tempos with 1/4 steps
    rings[4].init ((int) (sr * 0.2) + 8);
    rings[5].init ((int) (sr * 3.1) + 8);
    for (auto& d : declick) d = {};
    for (int l = 0; l < numLanes; ++l) { ls[l] = {}; ls[l].mix = pLaneMix[l]->load() * 0.01f; }
    lastGlobalStep = std::numeric_limits<int64_t>::min(); lastPattern = -1; wasPlaying = false; freePpq = 0; stepT = 0;
    pitchD = pitchOld = 2; pitchX = 1; pitchSemi = 0; crushPhase = 1; gateGain = 1; wreckIn = wreckOut = 0; tapeDelay = halfDelay = 0;
    echoTime = 0; echoSend = 0; waveBin = -1; binIn = binOut = 0;
    for (int c = 0; c < 2; ++c) { crushHold[c] = wreckLp[c] = echoLp[c] = echoHp[c] = 0; wreckX[c] = 0; svf1[c] = svf2[c] = 0; }
    split.prepare ({ sr, (juce::uint32) std::max (1, samplesPerBlock), 2 });
    split.reset(); splitHz = -1;
    mixAmt.reset (sr, 0.02);  mixAmt.setCurrentAndTargetValue (pMix->load() * 0.01f);
    outGain.reset (sr, 0.02); outGain.setCurrentAndTargetValue (dbToGain (pOutput->load()));
}

// Called on the first sample of every step: works out which lanes switch on, off, or carry over.
void GritRiotProcessor::startStep (int64_t gs, int length, int pat, double stepLen, double pairLen, bool forceNew)
{
    const int st = wrap (gs, length);
    const auto& grid = steps[(size_t) pat];
    for (int l = 0; l < numLanes; ++l)
    {
        auto& s = ls[l];
        s.was = s.active;
        const float v = pOn[l]->load() > 0.5f ? grid[(size_t) l][(size_t) st].load() : 0.0f;
        const bool now = v > 0.001f;
        if (now && (! s.active || forceNew))
        {
            s.t = 0;
            int run = 1; // how many steps in a row are drawn (tape stop and filter moves stretch over all of them)
            while (st + run < length && grid[(size_t) l][(size_t) (st + run)].load() > 0.001f) ++run;
            s.runLen = stepLen + (run - 1) * pairLen * 0.5;
            const bool cold = s.fade < 0.01f;
            if (l == tape) tapeDelay = 0;
            if (l == pitch && cold) { pitchSemi = 0; pitchX = 1; pitchD = pK[pitch][0]->load() > 0 ? 0.030 * sr : 2.0; }
            if (l == wreck && cold) wreckIn = wreckOut = 0;
            if (l == filter && cold) { filtLog = -1; filtTick = 0; for (int c = 0; c < 2; ++c) svf1[c] = svf2[c] = 0; }
            if (l == crush) crushPhase = 1.0;
        }
        s.active = now;
        if (now) s.val = v;
    }
}

// Pitch shifting reads the history at a different speed, so every few ms it has to jump back into range.
// Jumping to the spot where the waveform lines up best keeps notes clean instead of warbling.
void GritRiotProcessor::splicePitch (double ratio)
{
    auto& r = rings[4];
    const double xf = 0.007 * sr, lo = std::max (2.0, (ratio - 1.0) * xf + 3.0), hi = lo + 0.030 * sr;
    const bool up = ratio > 1.0 && pitchD <= lo, down = ratio < 1.0 && pitchD >= hi;
    if (! up && ! down) return;
    const int seg = (int) (0.010 * sr), hop = std::max (1, (int) (sr / 12000.0));
    const int here = (int) pitchD, minJump = (int) std::max (0.010 * sr, (ratio - 1.0) * xf), maxJump = minJump + (int) (0.018 * sr);
    auto score = [&] (int cand)
    {
        double xy = 0, yy = 1.0e-9;
        for (int i = 0; i < seg; i += hop) { const double a = r.mono (here + i), b = r.mono (cand + i); xy += a * b; yy += b * b; }
        return xy / std::sqrt (yy);
    };
    int best = up ? here + minJump : std::max (2, here - minJump); double bestS = -1.0e30;
    auto consider = [&] (int j) { const int c = up ? here + j : here - j; if (c < 2 || c + seg >= r.size - 6) return; const double s = score (c); if (s > bestS) { bestS = s; best = c; } };
    for (int j = minJump; j <= maxJump; j += hop) consider (j);
    const int coarse = std::abs (best - here);
    for (int j = coarse - hop + 1; j < coarse + hop; ++j) consider (j);
    pitchOld = pitchD; pitchD += best - here; pitchX = 0;
}

void GritRiotProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = std::min (buffer.getNumChannels(), 2), n = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch) buffer.clear (ch, 0, n);
    if (n == 0 || numCh == 0) return;

    // ---- where are we in the song? ----
    double bpm = fallbackBpm.load(), ppq = freePpq;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) if (*b > 5.0 && *b < 1000.0) bpm = *b;
            playing = pos->getIsPlaying();
            if (playing) if (auto q = pos->getPpqPosition()) ppq = *q;
        }
    hostBpm.store ((float) bpm);
    bpm = std::max (bpm, 30.0);
    const bool restarted = playing != wasPlaying;
    wasPlaying = playing;
    const double ppqInc = bpm / 60.0 / sr;

    // ---- settings for this block ----
    const double stepBeats = rateBeats ((int) pRate->load());
    const int length = juce::jlimit (1, numSteps, (int) pLength->load());
    const double swing = pSwing->load() * 0.01 * 0.5; // up to half a step late
    const int chain = (int) pChain->load(), selected = (int) pPattern->load();
    const double pairLen = 2.0 * stepBeats / ppqInc;
    float k[numLanes][numKnobs] {}, laneMix[numLanes];
    int ord[numLanes];
    for (int l = 0; l < numLanes; ++l)
    {
        for (int q = 0; q < specs[l].knobs; ++q) k[l][q] = pK[l][q]->load();
        laneMix[l] = pLaneMix[l]->load() * 0.01f;
        ord[l] = order[(size_t) l].load();
    }

    const float low = pLow->load();
    const bool useSplit = low >= 30.0f;
    if (useSplit && ! juce::exactlyEqual (low, splitHz)) { if (splitHz < 0) split.reset(); split.setCutoffFrequency (low); }
    splitHz = useSplit ? low : -1.0f;
    mixAmt.setTargetValue (pMix->load() * 0.01f);
    outGain.setTargetValue (dbToGain (pOutput->load()));
    const bool safe = pSafe->load() > 0.5f;

    auto pole = [this] (float seconds) { return std::exp (-1.0f / (seconds * (float) sr)); };
    const float jumpDecay = pole (0.0015f), rmsA = pole (0.030f), filtA = std::pow (pole (0.008f), 16.0f), mixA = pole (0.010f);
    const float fadeInc   = 1.0f / (0.002f * (float) sr);
    const float gateA     = pole (0.0006f + 0.03f * std::pow (k[gate][2] * 0.01f, 2.0f));
    const float glideA    = k[pitch][1] < 0.5f ? 0.0f : pole (k[pitch][1] * 0.0004f);
    const float stutKeep  = 1.0f - 0.6f * k[stutter][1] * 0.01f;
    const double wreckDrive = dbToGain (k[wreck][0]), wreckFold = k[wreck][1] * 0.01;
    const float  wreckA   = std::exp (-juce::MathConstants<float>::twoPi * std::min (0.45f * (float) sr, 900.0f * std::pow (24.0f, k[wreck][2] * 0.01f)) / (float) sr);
    const double tapeExp  = 0.4 + 2.6 * k[tape][1] * 0.01;
    const double halfRate = k[half][0] * 0.01;
    const double echoWant = juce::jlimit (32.0, sr * 3.0, echoBeats[juce::jlimit (0, 4, juce::roundToInt (k[echo][0]))] / ppqInc);
    if (echoTime <= 0.0) echoTime = echoWant;
    const float echoFb    = k[echo][1] * 0.01f, echoGlide = 1.0f - pole (0.06f), echoSendA = pole (0.002f);
    const float echoA     = std::exp (-juce::MathConstants<float>::twoPi * std::min (0.45f * (float) sr, 700.0f * std::pow (20.0f, k[echo][2] * 0.01f)) / (float) sr);
    const float echoH     = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 160.0f / (float) sr);
    float pk[2] {};

    for (int i = 0; i < n; ++i)
    {
        // ---- sequencer clock (swing pushes every second step late) ----
        const double sPos = (ppq + i * ppqInc) / stepBeats + 1.0e-9;
        const double pair = std::floor (sPos * 0.5), inPair = sPos - 2.0 * pair;
        const bool odd = inPair >= 1.0 + swing;
        const int64_t gs = (int64_t) pair * 2 + (odd ? 1 : 0);
        const int st = wrap (gs, length), pat = chainPattern (chain, floorDiv (gs, length), selected);
        bool stepStart = false;
        if (gs != lastGlobalStep || pat != lastPattern || (restarted && i == 0))
        {
            // Starting playback, looping back or switching pattern begins new runs; otherwise neighbouring steps join up.
            const bool fresh = gs != lastGlobalStep + 1 || pat != lastPattern || (restarted && i == 0) || st == 0;
            stepLenNow = pairLen * 0.5 * (odd ? 1.0 - swing : 1.0 + swing);
            stepT = 0; stepStart = true;
            startStep (gs, length, pat, stepLenNow, pairLen, fresh);
            lastGlobalStep = gs; lastPattern = pat;
            playingStep.store (st); playingPattern.store (pat);
        }

        float x[2], lo[2] {}, hi[2];
        for (int c = 0; c < 2; ++c)
        {
            x[c] = buffer.getSample (std::min (c, numCh - 1), i);
            if (! std::isfinite (x[c])) x[c] = 0.0f;
            if (useSplit) split.processSample (c, x[c], lo[c], hi[c]); else hi[c] = x[c];
        }
        float y[2] { hi[0], hi[1] };
        for (int l = 0; l < numLanes; ++l) { auto& s = ls[l]; if (! juce::exactlyEqual (s.mix, laneMix[l])) { s.mix = laneMix[l] + mixA * (s.mix - laneMix[l]); if (std::abs (s.mix - laneMix[l]) < 1.0e-5f) s.mix = laneMix[l]; } }

        for (int o = 0; o < numLanes; ++o)
        {
            const int l = ord[o];
            auto& s = ls[l];
            // Lanes that jump around in time are de-clicked; the others fade in and out over 2 ms.
            const bool left = stepStart && s.was && (! s.active || s.t == 0);
            if (l > half) s.fade = s.active ? std::min (1.0f, s.fade + fadeInc) : std::max (0.0f, s.fade - fadeInc);
            auto blend = [&y] (float f, const float* e) { for (int c = 0; c < 2; ++c) y[c] += f * (e[c] - y[c]); };

            switch (l)
            {
                case stutter:
                {
                    rings[0].push (y);
                    bool jump = stepStart && s.was; // starting from live audio is seamless; only leaving or restarting jumps
                    if (s.active)
                    {
                        static constexpr int allowed[] = { 2, 3, 4, 6, 8, 12, 16 };
                        const float want = std::max (2.0f, s.val * k[stutter][0]);
                        int reps = 2; for (int r : allowed) if ((float) r <= want + 0.01f) reps = r;
                        const int slice = std::max (32, (int) (stepLenNow / reps));
                        const int rep = (int) (stepT / slice);
                        if (stepStart) stutSlice = 0;
                        if (rep != stutSlice) { jump = true; stutSlice = rep; }
                        double u = (double) (stepT - (int64_t) rep * slice);
                        if (rep > 0 && std::abs (k[stutter][2]) > 0.5f) // CLIMB: every repeat is that much higher or lower
                        {
                            const double rate = std::exp2 (juce::jlimit (-36.0, 36.0, (double) k[stutter][2] * rep) / 12.0), before = u;
                            u = std::fmod (u * rate, (double) slice);
                            if (before >= 1.0 && u < rate && before * rate >= slice) jump = true;
                        }
                        float e[2]; rings[0].read ((double) stepT - u, e);
                        const float g = rep > 0 && stutKeep < 1.0f ? std::pow (stutKeep, (float) rep) : 1.0f;
                        e[0] *= g; e[1] *= g;
                        blend (rep > 0 ? s.mix : 1.0f, e);
                    }
                    declick[0].run (y, jump, jumpDecay);
                    break;
                }
                case reverse:
                {
                    rings[1].push (y);
                    bool jump = left;
                    if (s.active)
                    {
                        const auto chunk = juce::jlimit<int64_t> (64, (int64_t) (sr * 4.9), (int64_t) (juce::roundToInt (k[reverse][0]) * pairLen * 0.5));
                        const auto t = s.t % chunk;
                        if (t == 0 && s.t > 0) jump = true;
                        float e[2]; rings[1].read (2.0 * (double) t, e);
                        const float g = 1.0f - k[reverse][1] * 0.01f * (1.0f - (float) t / (float) chunk);
                        e[0] *= g; e[1] *= g;
                        if (t == 0 && k[reverse][1] > 0.5f) jump = true; // a swell starts quieter than the live sound
                        blend (s.val * s.mix, e);
                    }
                    declick[1].run (y, jump, jumpDecay);
                    break;
                }
                case tape:
                {
                    rings[2].push (y);
                    if (s.active)
                    {
                        const double p = std::min (1.0, (double) s.t / std::max (64.0, s.runLen * k[tape][0] * 0.01));
                        const double speed = 1.0 - s.val * (1.0 - std::pow (1.0 - p, tapeExp));
                        float e[2]; rings[2].read (tapeDelay, e);
                        tapeDelay += 1.0 - speed;
                        const float g = (float) std::min (1.0, speed * 8.0); // fade out as the platter comes to rest
                        e[0] *= g; e[1] *= g;
                        blend (s.mix, e);
                    }
                    declick[2].run (y, left, jumpDecay);
                    break;
                }
                case half:
                {
                    rings[3].push (y);
                    bool jump = left;
                    if (s.active)
                    {
                        const auto chunk = juce::jlimit<int64_t> (64, (int64_t) (sr * 12.0), (int64_t) (juce::roundToInt (k[half][1]) * pairLen * 0.5));
                        if (s.t % chunk == 0) { halfDelay = 0; if (s.t > 0) jump = true; }
                        float e[2]; rings[3].read (halfDelay, e);
                        halfDelay += 1.0 - halfRate;
                        blend (s.val * s.mix, e);
                    }
                    declick[3].run (y, jump, jumpDecay);
                    break;
                }
                case pitch:
                {
                    rings[4].push (y);
                    if (s.fade <= 0.0f) break;
                    const float target = std::round (k[pitch][0] * s.val);
                    pitchSemi = target + glideA * (pitchSemi - target);
                    const double ratio = std::exp2 ((double) pitchSemi / 12.0);
                    if (pitchX >= 1.0f && std::abs (pitchSemi) > 0.01f) splicePitch (ratio);
                    float e[2]; rings[4].read (std::max (0.0, pitchD), e);
                    if (pitchX < 1.0f)
                    {
                        float e2[2]; rings[4].read (std::max (0.0, pitchOld), e2);
                        const float w = pitchX * pitchX * (3.0f - 2.0f * pitchX);
                        for (int c = 0; c < 2; ++c) e[c] = e2[c] + w * (e[c] - e2[c]);
                        pitchX += 1.0f / (0.007f * (float) sr);
                        pitchOld += 1.0 - ratio;
                    }
                    pitchD += 1.0 - ratio;
                    blend (s.fade * s.mix, e);
                    break;
                }
                case crush:
                {
                    if (s.fade <= 0.0f) break;
                    const double hz = sr * std::pow (std::min (1.0, k[crush][1] * 1000.0 / sr), (double) s.val);
                    const float levels = std::exp2 (15.0f + s.val * (k[crush][0] - 16.0f));
                    crushPhase += hz / sr;
                    if (crushPhase >= 1.0)
                    {
                        crushPhase -= std::floor (crushPhase);
                        for (int c = 0; c < 2; ++c) crushHold[c] = std::round (y[c] * levels) / levels;
                    }
                    blend (s.fade * s.mix, crushHold);
                    break;
                }
                case wreck:
                {
                    if (s.fade <= 0.0f) break;
                    const double d = 1.0 + (wreckDrive - 1.0) * s.val;
                    float e[2];
                    for (int c = 0; c < 2; ++c)
                    {
                        const double u = y[c] * d, dx = u - wreckX[c];
                        const float v = (float) (std::abs (dx) > 1.0e-5 ? (shapeI (u, wreckFold) - shapeI (wreckX[c], wreckFold)) / dx
                                                                       : shape (0.5 * (u + wreckX[c]), wreckFold));
                        wreckX[c] = u;
                        wreckLp[c] = v + wreckA * (wreckLp[c] - v);
                        e[c] = wreckLp[c];
                    }
                    const float pin = y[0] * y[0] + y[1] * y[1], pout = e[0] * e[0] + e[1] * e[1];
                    wreckIn = pin + rmsA * (wreckIn - pin); wreckOut = pout + rmsA * (wreckOut - pout);
                    const float g = std::min (2.0f, 1.25f * std::sqrt ((wreckIn + 1.0e-12f) / (wreckOut + 1.0e-12f))); // about +2 dB
                    e[0] *= g; e[1] *= g;
                    blend (s.fade * s.mix, e);
                    break;
                }
                case filter:
                {
                    if (s.fade <= 0.0f) break;
                    const bool hp = k[filter][0] > 0.0f;
                    if (--filtTick <= 0)
                    {
                        filtTick = 16;
                        const float move = k[filter][2] * 0.01f, p = (float) std::min (1.0, (double) s.t / s.runLen);
                        const float amt = std::abs (k[filter][0]) * 0.01f * s.val * (1.0f - move + move * p);
                        const float hz = hp ? 30.0f * std::pow (200.0f, amt) : 18000.0f * std::pow (1.0f / 120.0f, amt);
                        const float lg = std::log (std::min (hz, (float) sr * 0.45f));
                        filtLog = filtLog < 0 ? lg : lg + filtA * (filtLog - lg);
                        filtG = std::tan (juce::MathConstants<float>::pi * std::exp (filtLog) / (float) sr);
                    }
                    const float r = 1.414f * std::pow (0.09f, k[filter][1] * 0.01f); // Q 0.7 .. ~8
                    const float a1 = 1.0f / (1.0f + filtG * (filtG + r)), a2 = filtG * a1, a3 = filtG * a2;
                    const float trim = 1.0f / (1.0f + 0.6f * k[filter][1] * 0.01f);
                    float e[2];
                    for (int c = 0; c < 2; ++c)
                    {
                        const float v3 = y[c] - svf2[c], v1 = a1 * svf1[c] + a2 * v3, v2 = svf2[c] + a2 * svf1[c] + a3 * v3;
                        svf1[c] = 2.0f * v1 - svf1[c]; svf2[c] = 2.0f * v2 - svf2[c];
                        e[c] = (hp ? y[c] - r * v1 - v2 : v2) * trim;
                    }
                    blend (s.fade * s.mix, e);
                    break;
                }
                case gate:
                {
                    float target = 1.0f;
                    if (s.active)
                    {
                        const double p = (double) stepT / stepLenNow * juce::roundToInt (k[gate][0]);
                        if (p - std::floor (p) >= k[gate][1] * 0.01) target = 1.0f - s.val * s.mix;
                    }
                    gateGain = target + gateA * (gateGain - target);
                    if (std::abs (gateGain - 1.0f) < 1.0e-5f) gateGain = 1.0f;
                    y[0] *= gateGain; y[1] *= gateGain;
                    break;
                }
                case echo:
                {
                    const float send = s.active ? s.val : 0.0f;
                    echoSend = send + echoSendA * (echoSend - send);
                    if (echoSend < 1.0e-6f) echoSend = 0.0f;
                    echoTime += echoGlide * (echoWant - echoTime);
                    if (std::abs (echoTime - echoWant) < 0.01) echoTime = echoWant;
                    float e[2]; rings[5].read (echoTime - 1.0, e);
                    float in[2];
                    for (int c = 0; c < 2; ++c)
                    {
                        echoLp[c] = e[c] + echoA * (echoLp[c] - e[c]);
                        echoHp[c] += echoH * (echoLp[c] - echoHp[c]);
                        in[c] = y[c] * echoSend + echoFb * std::tanh (echoLp[c] - echoHp[c]);
                        if (std::abs (in[c]) < 1.0e-7f) in[c] = 0.0f;
                        y[c] += s.mix * e[c];
                    }
                    rings[5].push (in);
                    break;
                }
                default: break;
            }
        }

        // ================= OUT =================
        const float m = mixAmt.getNextValue(), og = outGain.getNextValue();
        float out[2];
        for (int c = 0; c < 2; ++c)
        {
            out[c] = (lo[c] + hi[c] + m * (y[c] - hi[c])) * og;
            if (safe) out[c] = softClip (out[c]);
            if (! std::isfinite (out[c])) out[c] = 0.0f;
            pk[c] = std::max (pk[c], std::abs (out[c]));
        }
        if (numCh == 1) buffer.setSample (0, i, 0.5f * (out[0] + out[1]));
        else { buffer.setSample (0, i, out[0]); buffer.setSample (1, i, out[1]); }

        // ---- picture of the beat behind the grid ----
        const int bin = st * binsPerStep + juce::jlimit (0, binsPerStep - 1, (int) ((double) stepT / stepLenNow * binsPerStep));
        if (bin != waveBin)
        {
            if (waveBin >= 0) { waveIn[(size_t) waveBin].store (binIn); waveOut[(size_t) waveBin].store (binOut); }
            waveBin = bin; binIn = binOut = 0;
        }
        binIn = std::max (binIn, std::max (std::abs (x[0]), std::abs (x[1])));
        binOut = std::max (binOut, std::max (std::abs (out[0]), std::abs (out[1])));

        ++stepT;
        for (auto& s : ls) ++s.t;
    }

    freePpq = ppq + n * ppqInc;
    meterL.store (std::max (pk[0], meterL.load() * 0.85f));
    meterR.store (std::max (pk[1], meterR.load() * 0.85f));
}

//============================================================================== pattern editing
void GritRiotProcessor::patternEdited() { updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); }

int GritRiotProcessor::shownPattern() const
{
    if ((int) pChain->load() > 0 && pFollow->load() > 0.5f) return playingPattern.load();
    return juce::jlimit (0, numPatterns - 1, (int) pPattern->load());
}

void GritRiotProcessor::selectPattern (int i)
{
    if ((int) pChain->load() > 0 && pFollow->load() > 0.5f) setParam ("follow", 0); // picking one by hand means "let me look at this one"
    setParam ("pattern", (float) i);
}

void GritRiotProcessor::setStep (int p, int l, int s, float v)
{
    if (juce::isPositiveAndBelow (p, numPatterns) && juce::isPositiveAndBelow (l, numLanes) && juce::isPositiveAndBelow (s, numSteps))
        steps[(size_t) p][(size_t) l][(size_t) s].store (std::isfinite (v) ? juce::jlimit (0.0f, 1.0f, v) : 0.0f);
}

void GritRiotProcessor::moveLane (int from, int to)
{
    if (from == to || ! juce::isPositiveAndBelow (from, numLanes) || ! juce::isPositiveAndBelow (to, numLanes)) return;
    std::vector<int> o; for (auto& v : order) o.push_back (v.load());
    const int l = o[(size_t) from]; o.erase (o.begin() + from); o.insert (o.begin() + to, l);
    for (size_t i = 0; i < o.size(); ++i) order[i].store (o[i]);
    patternEdited();
}

void GritRiotProcessor::setParam (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id))
    {
        const float norm = p->convertTo0to1 (v);
        if (std::abs (norm - p->getValue()) < 1.0e-6f) return;
        p->beginChangeGesture();
        p->setValueNotifyingHost (norm);
        p->endChangeGesture();
    }
}

void GritRiotProcessor::pushUndo()
{
    undoStack.push_back (capture());
    if (undoStack.size() > 60) undoStack.erase (undoStack.begin());
    redoStack.clear();
}
void GritRiotProcessor::undo()
{
    if (undoStack.empty()) return;
    redoStack.push_back (capture());
    auto s = undoStack.back(); undoStack.pop_back(); apply (s); patternEdited();
}
void GritRiotProcessor::redo()
{
    if (redoStack.empty()) return;
    undoStack.push_back (capture());
    auto s = redoStack.back(); redoStack.pop_back(); apply (s); patternEdited();
}

// Random that follows beat-making habits: fills land late in the bar, the downbeat is mostly left alone,
// and only one of the four time effects plays at once so the groove survives.
void GritRiotProcessor::randomiseSteps (int only)
{
    pushUndo();
    const int pat = shownPattern(), len = juce::jlimit (1, numSteps, (int) pLength->load());
    const float chaos = pChaos->load() * 0.01f;
    static constexpr float density[numLanes] = { 0.20f, 0.13f, 0.08f, 0.06f, 0.18f, 0.28f, 0.38f, 0.25f, 0.30f, 0.14f };
    auto editable = [&] (int l) { return only >= 0 ? l == only : pLock[l]->load() < 0.5f; };

    for (int l = 0; l < numLanes; ++l)
    {
        if (! editable (l)) continue;
        const bool timeLane = l <= half;
        const float laneOn = only >= 0 ? 1.0f : 0.28f + 0.6f * chaos; // at low chaos most lanes stay empty
        const bool use = random.nextFloat() < laneOn;
        float hold = 0; int holdLeft = 0;
        for (int s = 0; s < numSteps; ++s)
        {
            float v = 0;
            if (use && s < len)
            {
                if (holdLeft > 0) { v = hold; --holdLeft; }
                else
                {
                    const float pos = (float) s / (float) len;
                    float w = density[l] * (0.4f + 1.8f * chaos);
                    if (timeLane || l == echo) w *= s == 0 ? 0.15f : 0.5f + 1.3f * pos;
                    else if (s % 4 == 0) w *= 0.7f;
                    if (random.nextFloat() < w)
                    {
                        v = l == tape || l == half ? 1.0f : 0.55f + 0.45f * random.nextFloat();
                        hold = v;
                        if (l == tape) holdLeft = 1 + random.nextInt (3);
                        else if (l == half) holdLeft = 3;
                        else if (l == reverse || l == wreck || l == filter) holdLeft = random.nextInt (4);
                    }
                }
                if (v > 0 && timeLane)
                    for (int o = 0; o <= half; ++o)
                        if (o != l && getStep (pat, o, s) > 0.0f && (o < l || ! editable (o))) { v = 0; holdLeft = 0; }
            }
            setStep (pat, l, s, v);
        }
        if (only >= 0) // the per-lane dice should always give you something
        {
            bool any = false;
            for (int s = 0; s < len; ++s) any = any || getStep (pat, l, s) > 0;
            if (! any) setStep (pat, l, len - 1, 1.0f);
        }
    }
    if (only < 0)
    {
        bool any = false;
        for (int l = 0; l < numLanes; ++l) for (int s = 0; s < len; ++s) any = any || getStep (pat, l, s) > 0;
        for (int l = gate; l >= 0 && ! any; --l) if (editable (l)) { setStep (pat, l, len - 1, 1.0f); any = true; }
    }
    patternEdited();
}

void GritRiotProcessor::randomiseKnobs (int only)
{
    pushUndo();
    auto r = [this] (float lo, float hi) { return lo + (hi - lo) * random.nextFloat(); };
    auto pick = [this] (std::initializer_list<float> v) { return *(v.begin() + random.nextInt ((int) v.size())); };
    const float v[numLanes][numKnobs] = {
        { pick ({ 2, 3, 4, 6, 8, 12 }), r (0, 40), pick ({ 0, 0, 0, 0, 1, 2, -2, 5, 12 }) },
        { pick ({ 1, 2, 4 }), pick ({ 0, 0, 40, 80 }), 0 },
        { r (60, 100), r (10, 80), 0 },
        { pick ({ 50, 50, 50, 75, 25 }), pick ({ 2, 4, 8 }), 0 },
        { pick ({ -12, -7, -5, 5, 7, 12, 12, -12 }), pick ({ 0, 0, 0, 40, 90 }), 0 },
        { r (3, 9), r (3, 12), 0 },
        { r (10, 32), r (0, 60), r (45, 95) },
        { pick ({ -1, -1, 1 }) * r (45, 90), r (10, 65), pick ({ 0, 0, 60, 100 }) },
        { pick ({ 1, 2, 2, 3, 4 }), r (30, 70), r (0, 40) },
        { pick ({ 0, 1, 2, 2, 3 }), r (25, 65), r (25, 70) },
    };
    for (int l = 0; l < numLanes; ++l)
        if (only >= 0 ? l == only : pLock[l]->load() < 0.5f)
            for (int q = 0; q < specs[l].knobs; ++q) setParam (knobId (l, q), v[l][q]);
}

void GritRiotProcessor::clearPattern()
{
    pushUndo();
    const int pat = shownPattern();
    for (int l = 0; l < numLanes; ++l) for (int s = 0; s < numSteps; ++s) setStep (pat, l, s, 0);
    patternEdited();
}

void GritRiotProcessor::copyPattern (int from, int to)
{
    pushUndo();
    for (int l = 0; l < numLanes; ++l) for (int s = 0; s < numSteps; ++s) setStep (to, l, s, getStep (from, l, s));
    patternEdited();
}

//============================================================================== presets
int GritRiotProcessor::numPresets() { return (int) riot::presets().size(); }
juce::String GritRiotProcessor::presetName (int i)  { return juce::isPositiveAndBelow (i, numPresets()) ? riot::presets()[(size_t) i].name : ""; }
juce::String GritRiotProcessor::presetGroup (int i) { return juce::isPositiveAndBelow (i, numPresets()) ? riot::presets()[(size_t) i].group : ""; }

void GritRiotProcessor::loadPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, numPresets())) return;
    pushUndo();
    const auto& p = riot::presets()[(size_t) index];
    presetLabel = p.name;
    for (int a = 0; a < numPatterns; ++a) for (int l = 0; l < numLanes; ++l) for (int s = 0; s < numSteps; ++s) setStep (a, l, s, 0);
    for (int l = 0; l < numLanes; ++l)
    {
        order[(size_t) l].store (l);
        for (int q = 0; q < specs[l].knobs; ++q) setParam (knobId (l, q), specs[l].k[q].def);
        setParam (juce::String (specs[l].id) + "_mix", specs[l].mix);
        setParam (juce::String (specs[l].id) + "_on", 1.0f);
    }
    for (auto& r : p.rows)
    {
        for (int s = 0; s < numSteps; ++s) { const float v = charToStep (r.steps[s]); setStep (0, r.lane, s, v); setStep (1, r.lane, s, v); }
        for (int q = 0; q < specs[r.lane].knobs; ++q) setParam (knobId (r.lane, q), r.k[q]);
        setParam (juce::String (specs[r.lane].id) + "_mix", r.mix);
    }
    if (p.fill)
        for (int s = 12; s < 16; ++s)
        {
            setStep (1, stutter, s, s < 14 ? 0.5f : 1.0f);
            setStep (1, reverse, s, 0); setStep (1, tape, s, 0); setStep (1, half, s, 0);
            setStep (1, filter, s, (float) (s - 11) * 0.25f);
        }
    setParam ("rate", (float) p.rate); setParam ("mix", p.mix); setParam ("lowsafe", p.low); setParam ("swing", p.swing);
    setParam ("length", 16); setParam ("pattern", 0); setParam ("chain", (float) p.chain); setParam ("follow", 1);
    if (! p.rows.empty()) uiLane.store (p.rows.front().lane);
    patternEdited();
}

juce::File GritRiotProcessor::userPresetFolder()
{ return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Grit Riot").getChildFile ("Presets"); }

juce::Array<juce::File> GritRiotProcessor::userPresets()
{
    auto f = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.riot");
    f.sort();
    return f;
}

bool GritRiotProcessor::saveUserPreset (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty() || ! userPresetFolder().createDirectory()) return false;
    presetLabel = clean;
    auto xml = capture().createXml();
    return xml != nullptr && xml->writeTo (userPresetFolder().getChildFile (clean + ".riot"));
}

bool GritRiotProcessor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::parseXML (file);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return false;
    pushUndo();
    apply (juce::ValueTree::fromXml (*xml));
    presetLabel = file.getFileNameWithoutExtension();
    patternEdited();
    return true;
}

//============================================================================== saving with the project
juce::ValueTree GritRiotProcessor::capture()
{
    auto state = apvts.copyState();
    state.setProperty ("preset", presetLabel, nullptr);
    juce::StringArray o; for (auto& v : order) o.add (specs[v.load()].id);
    state.setProperty ("order", o.joinIntoString (" "), nullptr);
    for (int p = 0; p < numPatterns; ++p)
    {
        juce::StringArray v;
        for (int l = 0; l < numLanes; ++l) for (int s = 0; s < numSteps; ++s) v.add (juce::String (getStep (p, l, s), 3));
        state.setProperty ("steps" + juce::String (p), v.joinIntoString (" "), nullptr);
    }
    return state;
}

void GritRiotProcessor::apply (const juce::ValueTree& saved)
{
    auto state = saved.createCopy();
    presetLabel = state.getProperty ("preset").toString();
    std::vector<int> o; // unknown or repeated names are ignored and missing ones go at the end, so a damaged file can't break the chain
    auto add = [&o] (int l) { if (std::find (o.begin(), o.end(), l) == o.end()) o.push_back (l); };
    for (auto& t : juce::StringArray::fromTokens (state.getProperty ("order").toString(), " ", ""))
        for (int l = 0; l < numLanes; ++l) if (t == specs[l].id) add (l);
    for (int l = 0; l < numLanes; ++l) add (l);
    for (size_t i = 0; i < o.size(); ++i) order[i].store (o[i]);
    for (int p = 0; p < numPatterns; ++p)
    {
        auto v = juce::StringArray::fromTokens (state.getProperty ("steps" + juce::String (p)).toString(), " ", "");
        for (int l = 0; l < numLanes; ++l) for (int s = 0; s < numSteps; ++s) setStep (p, l, s, v[l * numSteps + s].getFloatValue());
    }
    apvts.replaceState (state);
}

void GritRiotProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = capture();
    state.setProperty ("uiWidth", uiWidth.load(), nullptr);
    state.setProperty ("uiLane", uiLane.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void GritRiotProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            uiWidth.store ((int) state.getProperty ("uiWidth", 0));
            uiLane.store (juce::jlimit (0, numLanes - 1, (int) state.getProperty ("uiLane", 0)));
            apply (state);
            undoStack.clear(); redoStack.clear();
        }
}

juce::AudioProcessorEditor* GritRiotProcessor::createEditor() { return new GritRiotEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GritRiotProcessor(); }

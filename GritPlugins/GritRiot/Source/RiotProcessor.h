#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <array>
#include <vector>

// Grit Riot: a 16-step sequencer that switches ten effects on and off in time with the beat.
//
//   in --> Low Safe split --+-- lows (untouched) ------------------------------------+--> Output --> Safe
//                           +-- rest --> ten effects, in whatever order you drag them --> Mix --+
//
// Each step stores a height (0 = off, up to 1 = full), which sets how hard that effect hits on that step.
class GritRiotProcessor : public juce::AudioProcessor
{
public:
    static constexpr int numLanes = 10, numSteps = 16, numPatterns = 4, numKnobs = 3, binsPerStep = 12;
    enum Lane { stutter, reverse, tape, half, pitch, crush, wreck, filter, gate, echo };

    enum class Unit { plain, percent, times, steps, semitones, ms, bits, kHz, dB, note };
    struct KnobSpec { const char* name; float lo, hi, def, step; Unit unit; };
    struct LaneSpec { const char* id; const char* name; const char* tip; int knobs; KnobSpec k[numKnobs]; float mix; };
    static const LaneSpec& lane (int index);
    static juce::String knobText (const KnobSpec&, float value);

    GritRiotProcessor();
    ~GritRiotProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Grit Riot"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; } // echoes

    // Presets live in the plugin's own menu. Host "programs" stay at one so a host can never overwrite an edited pattern.
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;
    float param (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const juce::String& id, float value);

    static const juce::StringArray& rateNames();
    static double rateBeats (int index);
    static const juce::StringArray& chainNames();
    static int chainPattern (int chain, int64_t bar, int selected); // which pattern plays on a given pass

    // ---- pattern editing (message thread) ----
    float getStep (int pattern, int laneIdx, int step) const { return steps[(size_t) pattern][(size_t) laneIdx][(size_t) step].load(); }
    void  setStep (int pattern, int laneIdx, int step, float value);
    int   shownPattern() const; // the pattern on screen: the playing one while Follow is on, else the selected one
    void  selectPattern (int index);
    int   laneAt (int position) const { return order[(size_t) position].load(); }
    void  moveLane (int fromPosition, int toPosition);
    void  randomiseSteps (int onlyLane = -1);
    void  randomiseKnobs (int onlyLane = -1);
    void  clearPattern();
    void  copyPattern (int from, int to);
    void  patternEdited();
    juce::Random random;

    void pushUndo();
    void undo();
    void redo();
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }

    static int numPresets();
    static juce::String presetName (int index);
    static juce::String presetGroup (int index);
    void loadPreset (int index);
    static juce::File userPresetFolder();
    static juce::Array<juce::File> userPresets();
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::File&);
    juce::String presetLabel; // name shown in the preset box

    // ---- for the editor ----
    std::atomic<int> playingStep { -1 }, playingPattern { 0 };
    std::atomic<float> hostBpm { 140.0f }, meterL { 0.0f }, meterR { 0.0f };
    std::array<std::atomic<float>, numSteps * binsPerStep> waveIn, waveOut; // peaks across one pass of the pattern
    std::atomic<int> uiWidth { 0 }, uiLane { 0 };
    std::atomic<float> fallbackBpm { 140.0f };  // used when the host doesn't report a tempo

private:
    struct Ring // stereo history buffer, delay 0 = the newest sample
    {
        std::vector<float> d[2];
        int pos = 0, size = 0;
        void init (int n) { size = n; pos = 0; for (auto& v : d) v.assign ((size_t) n, 0.0f); }
        void push (const float* x) noexcept { if (++pos >= size) pos = 0; d[0][(size_t) pos] = x[0]; d[1][(size_t) pos] = x[1]; }
        float mono (int delay) const noexcept { int a = pos - delay; if (a < 0) a += size; return d[0][(size_t) a] + d[1][(size_t) a]; }
        void read (double delay, float* y) const noexcept // 4-point cubic, so slowed-down audio stays bright
        {
            delay = juce::jlimit (0.0, (double) size - 5.0, delay);
            const int i = (int) delay;
            const float f = (float) (delay - i);
            auto at = [this] (int c, int k) { int a = pos - k; if (a < 0) a += size; return d[c][(size_t) a]; };
            for (int c = 0; c < 2; ++c)
            {
                const float y1 = at (c, i);
                if (f == 0.0f) { y[c] = y1; continue; }
                const float y0 = i > 0 ? at (c, i - 1) : y1, y2 = at (c, i + 1), y3 = at (c, i + 2);
                const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
                y[c] = ((c3 * f + c2) * f + c1) * f + y1;
            }
        }
    };
    struct Declick // hides a jump in the signal by bleeding the difference away over a few ms
    {
        float last[2] {}, off[2] {};
        void run (float* y, bool jumped, float decay) noexcept
        {
            for (int c = 0; c < 2; ++c)
            {
                if (jumped) off[c] = last[c] - y[c];
                y[c] += off[c];
                off[c] *= decay;
                last[c] = y[c];
            }
        }
    };
    struct LaneState { bool active = false, was = false; float val = 0, fade = 0, mix = 1; int64_t t = 0; double runLen = 1; };

    void startStep (int64_t globalStep, int length, int pattern, double stepLen, double pairLen, bool forceNew);
    void splicePitch (double ratio);

    double sr = 44100.0;
    std::array<std::array<std::array<std::atomic<float>, numSteps>, numLanes>, numPatterns> steps;
    std::array<std::atomic<int>, numLanes> order;

    LaneState ls[numLanes];
    Ring rings[6];               // stutter, reverse, tape, half, pitch, echo
    Declick declick[4];
    int64_t lastGlobalStep = std::numeric_limits<int64_t>::min();
    int lastPattern = -1;
    bool wasPlaying = false;
    double freePpq = 0.0, stepLenNow = 1.0;
    int64_t stepT = 0;
    int stutSlice = 0;
    double tapeDelay = 0, halfDelay = 0;
    double pitchD = 2, pitchOld = 2; float pitchX = 1, pitchSemi = 0;
    float crushHold[2] {}; double crushPhase = 1.0;
    double wreckX[2] {}; float wreckIn = 0, wreckOut = 0, wreckLp[2] {};
    float svf1[2] {}, svf2[2] {}, filtLog = 0, filtG = 0; int filtTick = 0;
    float gateGain = 1.0f;
    double echoTime = 0; float echoLp[2] {}, echoHp[2] {}, echoSend = 0;
    int waveBin = -1; float binIn = 0, binOut = 0;
    juce::dsp::LinkwitzRileyFilter<float> split;
    float splitHz = -1.0f;
    juce::SmoothedValue<float> mixAmt, outGain;

    std::atomic<float>* pPattern, * pChain, * pFollow, * pRate, * pLength, * pSwing, * pMix, * pLow, * pOutput, * pSafe, * pChaos;
    std::atomic<float>* pOn[numLanes], * pK[numLanes][numKnobs], * pLaneMix[numLanes], * pLock[numLanes];

    juce::ValueTree capture();
    void apply (const juce::ValueTree&);
    std::vector<juce::ValueTree> undoStack, redoStack;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GritRiotProcessor)
};

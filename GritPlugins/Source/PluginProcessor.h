#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <array>

// ITU-R BS.1770 style short-term (3 s) loudness meter.
struct LoudnessMeter
{
    void prepare (double sampleRate);
    void reset();
    void push (float l, float r) noexcept;

    std::atomic<float> lufs { -70.0f };

private:
    juce::dsp::IIR::Filter<float> shelf[2], hpf[2];
    double blockSum = 0.0;
    int blockCount = 0, blockLen = 4800;
    std::array<double, 30> ring {};
    int ringPos = 0, filled = 0;
};

// Grit Bus v1.3: one-stop "dark, distorted, bass-heavy" mix/master chain.
// Signal flow:
//   Input -> Low cut -> Sub shelf -> Mud cut
//   -> [4x OS] Bass Drive (808 band) + Drive (parallel) [/OS]
//   -> Punch (transient restore) -> Glue compressor (sidechain HPF)
//   -> Air -> Width + mono bass -> [4x OS] Clipper [/OS] -> Output
//   -> optional loudness Match, A/B Compare against latency-aligned dry
class GritBusProcessor : public juce::AudioProcessor
{
public:
    GritBusProcessor();
    ~GritBusProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Grit Bus"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    // ---- Monitoring (deliberately NOT parameters and NOT saved, so they can never end up in an export by accident) ----
    enum ListenMode { listenStereo = 0, listenMono, listenPhone, listenSub };
    std::atomic<bool> compareOn { false }, matchOn { false };
    std::atomic<int> listenMode { listenStereo };
    bool isMonitoring() const noexcept { return compareOn.load() || matchOn.load() || listenMode.load() != listenStereo; }

    // ---- User presets ----
    static juce::File getUserPresetFolder();
    juce::StringArray getUserPresetNames() const;
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::String& name);
    juce::String getUserPresetName() const { return userPresetName; }
    bool isPresetModified() const;
    int getNumFactoryPresets() const;

    // ---- Meters read by the editor ----
    std::atomic<float> meterCorrelation { 1.0f };
    std::atomic<float> meterGainReductionDb { 0.0f };
    std::atomic<float> meterOutL { 0.0f }, meterOutR { 0.0f };
    std::atomic<float> meterClipDb { 0.0f };
    std::atomic<float> meterPunchDb { 0.0f };
    std::atomic<float> meterMatchDb { 0.0f };
    LoudnessMeter loudIn, loudOut;

    // ---- Analyzer feed (audio thread writes, UI thread reads) ----
    static constexpr int analyzerFifoSize = 16384;
    juce::AbstractFifo analyzerFifo { analyzerFifoSize };
    std::array<float, analyzerFifoSize> analyzerData {};
    double getCurrentSampleRate() const noexcept { return sr; }

    // Editor size and page (persisted)
    std::atomic<int> uiWidth { 0 };
    std::atomic<int> uiPage { 0 };
    std::atomic<float> meterThumpDb { 0.0f }, meterDirtActivity { 0.0f };

private:
    void updateFilters (float subPct, float mudPct, float airPct);
    void snapshotPreset();
    juce::String userPresetName;
    std::vector<float> presetSnapshot;
    static float saturate (float x, int mode) noexcept;

    double sr = 44100.0;
    int currentProgram = 0;
    int latency = 0;

    using IIR = juce::dsp::IIR::Filter<float>;
    using Coeffs = juce::dsp::IIR::Coefficients<float>;
    IIR lowCut[2], lowCut2[2], subShelf[2], mudBell[2], airShelf[2];
    IIR bassFizzLP[2];   // runs at the oversampled rate
    IIR scHpf[2];        // compressor sidechain high-pass
    IIR phoneHp[2], phoneHp2[2], phonePeak[2], phoneLp[2], subSoloLp[2], subSoloLp2[2];
    float corrLR = 0.0f, corrLL = 0.0f, corrRR = 0.0f;
    float dcState[2] {}, dcPrevIn[2] {};

    juce::dsp::LinkwitzRileyFilter<float> crossover;      // mono-bass split (base rate)
    juce::dsp::LinkwitzRileyFilter<float> bassSplit;      // bass-drive split (oversampled rate)
    juce::dsp::LinkwitzRileyFilter<float> dirtSplit;      // DIRT macro split (oversampled rate)
    juce::dsp::LinkwitzRileyFilter<float> thumpSplit;     // THUMP macro split (base rate)
    IIR dirtPre[2], dirtPost[2], dirtLP[2];               // DIRT macro emphasis filters (oversampled rate)
    float thumpFastL = 0, thumpSlowL = 0, thumpFast = 0, thumpSlow = 0;

    std::unique_ptr<juce::dsp::Oversampling<float>> satOS, clipOS;

    // Dry path for A/B compare
    juce::AudioBuffer<float> dryDelayBuf, dryBlock;
    int dryWritePos = 0;

    float compEnvDb = 0.0f;
    float punchFast = 0.0f, punchSlow = 0.0f;

    juce::SmoothedValue<float> inGain, outGain, driveGain, mixAmt, clipGain, ceilingLin, widthAmt,
                               bassGain, bassAmt, wetAmt, matchGain, subPct, mudPct, airPct,
                               thumpAmt, dirtAmt;

    std::atomic<float>* pInput, * pSub, * pMud, * pBass, * pDrive, * pMode, * pMix, * pPunch, * pGlue,
                       * pAir, * pWidth, * pMonoBass, * pClip, * pClipStyle, * pCeiling, * pOutput, * pThump, * pDirt;


    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GritBusProcessor)
};

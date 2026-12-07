#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <array>
#include <vector>

// Grit Space: reverb + tempo-synced delay that makes a beat sound fuller without muddying the low end.
//
//   dry ----------------------------------------------------------------+--> Safe --> Output
//    |                                                                  |
//    +--> send filter (Low Cut, 14 kHz LP) --+--> Pre-delay -> diffusion -> 8-line FDN reverb --+
//                                            +--> Delay (sync, feedback w/ tone + drive, ping-pong) --+
//                                                       wet = (reverb + delay) * width * SPACE * ducking
class GritSpaceProcessor : public juce::AudioProcessor
{
public:
    GritSpaceProcessor();
    ~GritSpaceProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Grit Space"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    static const juce::StringArray& syncNames();
    static float syncBeats (int index);

    // Meters / info for the editor
    std::atomic<float> meterDuckDb { 0.0f }, meterWet { 0.0f }, meterOutL { 0.0f }, meterOutR { 0.0f };
    std::atomic<float> hostBpm { 140.0f }, delayMs { 0.0f };
    std::atomic<int> uiWidth { 0 };
    bool isPresetModified() const;

    // test hook: tempo used when the host doesn't report one
    std::atomic<float> fallbackBpm { 140.0f };

private:
    double sr = 44100.0;
    int currentProgram = 0;
    std::vector<float> presetSnapshot;
    void snapshotPreset();

    // ---- send filters ----
    juce::dsp::IIR::Filter<float> sendHp1[2], sendHp2[2], sendLp[2];
    float lastLowCut = -1.0f;

    // ---- reverb ----
    static constexpr int numLines = 8;
    struct DelayLine
    {
        std::vector<float> buf;
        int pos = 0;
        void init (int size) { buf.assign ((size_t) size, 0.0f); pos = 0; }
        void push (float x) noexcept { buf[(size_t) pos] = x; if (++pos >= (int) buf.size()) pos = 0; }
        float read (float delaySamples) const noexcept // fractional, linear interpolation
        {
            const int size = (int) buf.size();
            float rp = (float) pos - delaySamples;
            while (rp < 0.0f) rp += (float) size;
            const int i0 = (int) rp;
            const float frac = rp - (float) i0;
            const int i1 = (i0 + 1) % size;
            return buf[(size_t) (i0 % size)] * (1.0f - frac) + buf[(size_t) i1] * frac;
        }
    };
    DelayLine preDelay;
    DelayLine fdn[numLines];
    float fdnLen[numLines] {};
    float dampState[numLines] {};
    struct Allpass { DelayLine d; float len = 1; float g = 0.7f; };
    Allpass diffusers[4];
    float lfoPhase[2] {};
    float revHp[2] {};  // DC/rumble guard on the reverb output

    // ---- delay ----
    DelayLine dly[2];
    float dlyTimeSmoothed = 0.0f;
    float fbLp[2] {}, fbHp[2] {}, fbHpIn[2] {};

    // ---- ducking ----
    float duckEnv = 0.0f;

    juce::SmoothedValue<float> wetGain, verbGain, delayGain, widthAmt, outGain, fbAmt;

    std::atomic<float>* pSpace, * pVerb, * pSize, * pDecay, * pPre, * pTone, * pLowCut, * pMod,
                       * pDelay, * pSync, * pFeedback, * pDTone, * pDrive, * pPing, * pDuck, * pWidth, * pOutput, * pSafe;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GritSpaceProcessor)
};

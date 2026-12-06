#pragma once

#include "PluginProcessor.h"

class GritLookAndFeel : public juce::LookAndFeel_V4
{
public:
    GritLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
};

//==============================================================================
class SpectrumView : public juce::Component
{
public:
    explicit SpectrumView (GritBusProcessor& p);
    void update();          // call from the UI timer
    void paint (juce::Graphics&) override;

private:
    static constexpr int fftOrder = 12, fftSize = 1 << fftOrder;
    GritBusProcessor& proc;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::array<float, fftSize> ring {};
    int ringPos = 0;
    std::array<float, fftSize * 2> fftData {};
    std::array<float, fftSize / 2> levels {};
    bool hasData = false;
};

//==============================================================================
class GritContent : public juce::Component
{
public:
    static constexpr int designW = 940, designH = 620;

    explicit GritContent (GritBusProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    void setupKnob (Knob&, const juce::String& paramId, const juce::String& name, const juce::String& tip);

    GritBusProcessor& proc;
    SpectrumView spectrum;

    Knob input, sub, mud, bass, drive, mix, punch, glue, air, width, clip, ceiling, output;
    juce::ComboBox modeBox, presetBox, listenBox, clipStyleBox;
    juce::Label modeLabel, clipStyleLabel, monitorBanner;
    void rebuildPresetMenu();
    void promptSavePreset();
    juce::String presetDisplayText() const;
    float corrDisplay = 1.0f;
    juce::ToggleButton monoBassButton { "MONO BASS" }, compareButton { "A/B: HEAR ORIGINAL" }, matchButton { "LEVEL MATCH" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAttachment, clipStyleAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> monoAttachment;
    static constexpr int userIdBase = 100, saveId = 9000, folderId = 9001;

    struct Section { juce::String title; juce::Rectangle<int> area; };
    std::vector<Section> sections;
    juce::Rectangle<int> meterArea, loudArea, spectrumArea;

    float grDisplay = 0.0f, clipDisplay = 0.0f, punchDisplay = 0.0f, outL = 0.0f, outR = 0.0f, peakHold = 0.0f;
    int peakHoldTicks = 0;
};

//==============================================================================
class GritBusEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit GritBusEditor (GritBusProcessor&);
    ~GritBusEditor() override;
    void resized() override;
    void refreshNow() { content.tick(); } // used by the offline test

private:
    void timerCallback() override;

    GritBusProcessor& proc;
    GritLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };
    GritContent content;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GritBusEditor)
};

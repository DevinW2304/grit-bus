#pragma once

#include "SpaceProcessor.h"
#include "../../Shared/GritStyle.h"

class SpaceContent : public juce::Component
{
public:
    static constexpr int designW = 960, designH = 560;
    explicit SpaceContent (GritSpaceProcessor&);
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
    void setupKnob (Knob&, const juce::String& id, const juce::String& name, const juce::String& tip);

    GritSpaceProcessor& proc;
    Knob space, verb, size, decay, pre, tone, lowcut, mod, delay, feedback, dtone, drive, duck, width, output;
    juce::ComboBox syncBox, presetBox;
    juce::Label syncLabel;
    juce::ToggleButton pingButton { "PING-PONG" }, safeButton { "SAFE" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> syncAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> pingAttachment, safeAttachment;

    struct Section { juce::String title; juce::Rectangle<int> area; };
    std::vector<Section> sections;
    juce::Rectangle<int> meterArea, infoArea;
    float duckDisp = 0, wetDisp = 0, outL = 0, outR = 0;
};

class GritSpaceEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit GritSpaceEditor (GritSpaceProcessor&);
    ~GritSpaceEditor() override;
    void resized() override;
    void refreshNow() { content.tick(); }

private:
    void timerCallback() override { content.tick(); }
    GritSpaceProcessor& proc;
    GritLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };
    SpaceContent content;
};

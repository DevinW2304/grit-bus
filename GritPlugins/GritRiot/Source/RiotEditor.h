#pragma once

#include "RiotProcessor.h"
#include "RiotStyle.h"

// The dark screen: waveform on top, one row per effect in the order the sound passes through them.
//   Step cells:  click = on/off, drag up/down = height, drag sideways = paint, right-click = erase
//   Names:       click = show its knobs, drag up/down = change its place in the chain
class RiotScreen : public juce::Component, public juce::TooltipClient
{
public:
    static constexpr int width = 1140, waveH = 54, numH = 18, rowH = 32, nameW = 172, toolW = 74;
    static constexpr int gridTop = waveH + numH, height = gridTop + rowH * GritRiotProcessor::numLanes + 6;

    explicit RiotScreen (GritRiotProcessor& p) : proc (p) { setWantsKeyboardFocus (true); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hoverRow = -1; repaint(); }
    juce::String getTooltip() override;
    juce::Rectangle<float> cell (int row, int step) const;
    juce::Rectangle<int> tool (int row, int which) const; // 0 = lamp, 1 = dice, 2 = lock
    void tick();
    std::function<void()> onSelect;

private:
    int rowAt (float y) const { return y < gridTop ? -1 : juce::jlimit (-1, GritRiotProcessor::numLanes - 1, ((int) y - gridTop) / rowH); }
    int stepAt (float x) const { return juce::jlimit (0, GritRiotProcessor::numSteps - 1, (int) ((x - (float) nameW) / cellW())); }
    static float cellW() { return (float) (width - nameW - toolW) / (float) GritRiotProcessor::numSteps; }

    GritRiotProcessor& proc;
    enum class Drag { none, cells, name } drag = Drag::none;
    int dragLane = -1, dragStep = -1, dragPattern = 0, dragRow = -1, dropRow = -1, hoverRow = -1, lastPlay = -2;
    bool painted = false, erasing = false, wasOn = false;
    float startValue = 0, brush = 1;
    juce::uint32 lastHash = 0;
};

// Draws what the selected effect does, using its current knob settings.
class RiotGraph : public juce::Component
{
public:
    explicit RiotGraph (GritRiotProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
private:
    GritRiotProcessor& proc;
};

class RiotContent : public juce::Component
{
public:
    static constexpr int designW = 1180, designH = 694;
    explicit RiotContent (GritRiotProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();
    void selectLane (int lane);

private:
    using APVTS = juce::AudioProcessorValueTreeState;
    struct Knob { juce::Slider slider; juce::String name; std::unique_ptr<APVTS::SliderAttachment> attachment; };

    void setupKnob (Knob&, const juce::String& tip, bool field = false);
    void bind (Knob&, const juce::String& id, const juce::String& name);
    void setupButton (juce::TextButton&, const juce::String& tip, std::function<void()>, bool primary = false);
    void showPresetMenu();
    void stepPreset (int delta);
    void savePreset();

    GritRiotProcessor& proc;
    RiotScreen screen;
    RiotGraph graph;
    Knob lane[4], length, swing, chaos, low, mix, output;
    int shownLane = -1, shownPattern = -1;
    juce::ToggleButton safe { "SAFE" }, follow { "FOLLOW" };
    std::unique_ptr<APVTS::ButtonAttachment> safeAtt, followAtt;
    juce::ComboBox rateBox, chainBox;
    std::unique_ptr<APVTS::ComboBoxAttachment> rateAtt, chainAtt;
    juce::TextButton patternButtons[GritRiotProcessor::numPatterns];
    juce::TextButton presetButton, prev { "<" }, next { ">" }, save { "SAVE" }, undo { "UNDO" }, redo { "REDO" }, copy { "COPY" }, clear { "CLEAR" },
                     randSteps { "STEPS" }, randKnobs { "KNOBS" };
    juce::Rectangle<int> meterArea { 1016, 22, 144, 16 };
    float outL = 0, outR = 0;
    std::unique_ptr<juce::AlertWindow> dialog;
};

class GritRiotEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit GritRiotEditor (GritRiotProcessor&);
    ~GritRiotEditor() override;
    void resized() override;
    void refreshNow() { content.tick(); }
    RiotContent& getContent() { return content; }

private:
    void timerCallback() override { content.tick(); }
    juce::SharedResourcePointer<riot::Fonts> fonts;
    GritRiotProcessor& proc;
    riot::Look look;
    juce::TooltipWindow tooltips { this, 650 };
    RiotContent content;
};

#pragma once
// Shared look for the Grit plugins (Grit Bus, Grit Space, Grit Riot).
#include <juce_gui_basics/juce_gui_basics.h>

class GritLookAndFeel : public juce::LookAndFeel_V4
{
public:
    GritLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
};


namespace Colours
{
    inline const juce::Colour bg       { 0xff111114 };
    inline const juce::Colour panel    { 0xff1b1b20 };
    inline const juce::Colour edge     { 0xff2c2c34 };
    inline const juce::Colour text     { 0xffd8d8de };
    inline const juce::Colour dim      { 0xff7a7a86 };
    inline const juce::Colour accent   { 0xffff4a2b };  // hot red-orange
    inline const juce::Colour accent2  { 0xffffa33a };
    inline const juce::Colour good     { 0xff4ad991 };
}

//==============================================================================
inline GritLookAndFeel::GritLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, Colours::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, Colours::text);
    setColour (juce::ComboBox::backgroundColourId, Colours::panel);
    setColour (juce::ComboBox::outlineColourId, Colours::edge);
    setColour (juce::ComboBox::textColourId, Colours::text);
    setColour (juce::ComboBox::arrowColourId, Colours::accent);
    setColour (juce::PopupMenu::backgroundColourId, Colours::panel);
    setColour (juce::PopupMenu::textColourId, Colours::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Colours::accent);
    setColour (juce::TooltipWindow::backgroundColourId, Colours::panel.brighter (0.1f));
    setColour (juce::TooltipWindow::textColourId, Colours::text);
    setColour (juce::TooltipWindow::outlineColourId, Colours::accent);
}

inline void GritLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                        float startAngle, float endAngle, juce::Slider& s)
{
    auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
    const float radius = std::min (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float lineW = std::max (3.0f, radius * 0.14f);
    const float arcR = radius - lineW * 0.5f;
    const float angle = startAngle + pos * (endAngle - startAngle);

    juce::Path track;
    track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (Colours::edge);
    g.strokePath (track, { lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });

    // bipolar knobs (dB gain) draw from the centre
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
    if (std::abs (angle - from) > 0.01f)
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, std::min (from, angle), std::max (from, angle), true);
        g.setGradientFill (juce::ColourGradient (Colours::accent2, centre.x - radius, centre.y + radius,
                                                 Colours::accent, centre.x + radius, centre.y - radius, false));
        g.strokePath (value, { lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
    }

    const float knobR = arcR - lineW * 1.3f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2e2e36), centre.x, centre.y - knobR,
                                             juce::Colour (0xff17171b), centre.x, centre.y + knobR, false));
    g.fillEllipse (centre.x - knobR, centre.y - knobR, knobR * 2.0f, knobR * 2.0f);
    g.setColour (s.isMouseOverOrDragging() ? Colours::accent.withAlpha (0.6f) : Colours::edge.brighter (0.2f));
    g.drawEllipse (centre.x - knobR, centre.y - knobR, knobR * 2.0f, knobR * 2.0f, 1.0f);

    juce::Path pointer;
    pointer.addRoundedRectangle (-1.5f, -knobR * 0.9f, 3.0f, knobR * 0.45f, 1.5f);
    g.setColour (Colours::text);
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre));
}

inline void GritLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (2.0f);
    const bool on = b.getToggleState();
    const auto onColour = b.getProperties().getWithDefault ("onColour", (int) Colours::accent.getARGB());
    g.setColour (on ? juce::Colour ((juce::uint32) (int) onColour) : Colours::panel);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (highlighted ? Colours::accent : Colours::edge);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
    g.setColour (on ? juce::Colours::black : Colours::dim);
    g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    g.drawText (b.getButtonText(), r, juce::Justification::centred);
}


#pragma once
// Grit Riot's look: the faceplate of a late-80s sampler. Putty-coloured panel, dark screen, one orange accent.
#include <juce_gui_basics/juce_gui_basics.h>
#include "RiotAssets.h"

namespace riot
{
    namespace col
    {
        const juce::Colour face { 0xffd3cdbf }, faceHi { 0xffe0dbcf }, line { 0xffa9a291 }, ink { 0xff1e1c19 }, inkDim { 0xff575146 },
                           screen { 0xff17181a }, cell { 0xff26282b }, cellBeat { 0xff303236 }, screenLine { 0xff36383c },
                           bone { 0xffe6dfcf }, boneDim { 0xff98948a }, accent { 0xffe8481c }, ok { 0xff7f9f6a };
    }

    struct Fonts // embedded, so the plugin looks the same on Mac and Windows
    {
        juce::Typeface::Ptr medium = juce::Typeface::createSystemTypefaceFor (RiotAssets::BarlowCondensedMedium_ttf, RiotAssets::BarlowCondensedMedium_ttfSize);
        juce::Typeface::Ptr bold   = juce::Typeface::createSystemTypefaceFor (RiotAssets::BarlowCondensedBold_ttf, RiotAssets::BarlowCondensedBold_ttfSize);
        juce::Typeface::Ptr mono   = juce::Typeface::createSystemTypefaceFor (RiotAssets::DMMonoMedium_ttf, RiotAssets::DMMonoMedium_ttfSize);
    };
    inline juce::Font medium (float h, float track = 0.0f) { juce::SharedResourcePointer<Fonts> f; return juce::Font (juce::FontOptions (f->medium).withHeight (h).withKerningFactor (track)); }
    inline juce::Font bold   (float h, float track = 0.0f) { juce::SharedResourcePointer<Fonts> f; return juce::Font (juce::FontOptions (f->bold).withHeight (h).withKerningFactor (track)); }
    inline juce::Font mono   (float h)                     { juce::SharedResourcePointer<Fonts> f; return juce::Font (juce::FontOptions (f->mono).withHeight (h)); }

    class Look : public juce::LookAndFeel_V4
    {
    public:
        Look()
        {
            setColour (juce::Label::textColourId, col::ink);
            setColour (juce::Slider::textBoxTextColourId, col::ink);
            setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            setColour (juce::Slider::textBoxHighlightColourId, col::accent.withAlpha (0.4f));
            setColour (juce::TextEditor::textColourId, col::bone);
            setColour (juce::TextEditor::backgroundColourId, col::screen);
            setColour (juce::TextEditor::highlightColourId, col::accent.withAlpha (0.5f));
            setColour (juce::TextEditor::focusedOutlineColourId, col::accent);
            setColour (juce::CaretComponent::caretColourId, col::accent);
            setColour (juce::PopupMenu::backgroundColourId, col::screen);
            setColour (juce::PopupMenu::textColourId, col::bone);
            setColour (juce::PopupMenu::headerTextColourId, col::boneDim);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, col::accent);
            setColour (juce::PopupMenu::highlightedTextColourId, col::ink);
            setColour (juce::AlertWindow::backgroundColourId, col::face);
            setColour (juce::AlertWindow::textColourId, col::ink);
            setColour (juce::AlertWindow::outlineColourId, col::line);
        }
        juce::Font getTextButtonFont (juce::TextButton&, int) override { return bold (15.0f, 0.04f); }
        juce::Font getComboBoxFont (juce::ComboBox&) override          { return medium (17.0f); }
        juce::Font getPopupMenuFont() override                         { return medium (17.0f); }
        juce::Font getAlertWindowTitleFont() override                  { return bold (20.0f); }
        juce::Font getAlertWindowMessageFont() override                { return medium (17.0f); }
        juce::Font getAlertWindowFont() override                       { return medium (17.0f); }
        juce::Font getLabelFont (juce::Label& l) override              { return dynamic_cast<juce::Slider*> (l.getParentComponent()) ? mono (14.0f) : l.getFont(); }

        // ---- knob: flat charcoal cap, printed scale around it, orange arc for the value ----
        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
        {
            auto b = juce::Rectangle<int> (x, y, w, h).toFloat();
            const float r = std::min (b.getWidth(), b.getHeight()) * 0.5f - 2.0f;
            const auto c = b.getCentre();
            const float ang = a0 + pos * (a1 - a0), capR = r * 0.70f, tick0 = r * 0.90f;
            g.setColour (col::inkDim.withAlpha (0.7f));
            for (int i = 0; i <= 10; ++i)
            {
                const float t = a0 + (a1 - a0) * (float) i / 10.0f;
                const bool major = i % 5 == 0;
                g.drawLine ({ c.getPointOnCircumference (tick0, t), c.getPointOnCircumference (major ? r + 1.5f : r - 0.5f, t) }, major ? 1.6f : 1.0f);
            }
            const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
            const float from = bipolar ? (float) (a0 + (a1 - a0) * s.valueToProportionOfLength (0.0)) : a0;
            if (std::abs (ang - from) > 0.01f)
            {
                juce::Path p; p.addCentredArc (c.x, c.y, r * 0.80f, r * 0.80f, 0, std::min (from, ang), std::max (from, ang), true);
                g.setColour (col::accent); g.strokePath (p, juce::PathStrokeType (r * 0.10f));
            }
            g.setColour (juce::Colour (0xff34312c)); g.fillEllipse (juce::Rectangle<float> (capR * 2, capR * 2).withCentre (c));
            g.setColour (juce::Colour (0xff45413a)); g.fillEllipse (juce::Rectangle<float> (capR * 1.62f, capR * 1.62f).withCentre (c));
            if (s.isMouseOverOrDragging() || s.hasKeyboardFocus (false)) { g.setColour (col::accent); g.drawEllipse (juce::Rectangle<float> (capR * 2, capR * 2).withCentre (c), 1.5f); }
            g.setColour (col::bone);
            g.drawLine ({ c.getPointOnCircumference (capR * 0.35f, ang), c.getPointOnCircumference (capR * 0.96f, ang) }, std::max (2.0f, r * 0.08f));
        }

        // ---- small number field you drag sideways ----
        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider& s) override
        {
            auto b = juce::Rectangle<int> (x, y, w, h).toFloat();
            g.setColour (col::screen); g.fillRoundedRectangle (b, 3.0f);
            g.setColour (col::accent); g.fillRect (b.withTrimmedTop (b.getHeight() - 3.0f).withWidth (juce::jlimit (0.0f, b.getWidth(), pos - b.getX())));
            if (s.isMouseOverOrDragging()) { g.setColour (col::accent); g.drawRoundedRectangle (b.reduced (0.5f), 3.0f, 1.0f); }
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            const bool primary = b.getProperties()["primary"], on = b.getToggleState();
            g.setColour (on || primary ? (down ? col::accent.darker (0.2f) : col::accent) : down ? col::line : over && b.isEnabled() ? col::faceHi : col::face);
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (b.hasKeyboardFocus (true) ? col::accent : on || primary ? col::accent.darker (0.35f) : b.isEnabled() ? col::inkDim : col::line);
            g.drawRoundedRectangle (r, 3.0f, 1.0f);
        }
        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
        {
            g.setFont (getTextButtonFont (b, b.getHeight()));
            g.setColour (b.isEnabled() ? col::ink : col::ink.withAlpha (0.38f));
            g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (3, 0), juce::Justification::centred, 1);
        }
        void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override // a small lamp and its label
        {
            auto r = b.getLocalBounds().toFloat();
            auto lamp = r.removeFromLeft (16.0f).withSizeKeepingCentre (10.0f, 10.0f);
            g.setColour (b.getToggleState() ? col::accent : col::face.darker (0.25f)); g.fillEllipse (lamp);
            g.setColour (over || b.hasKeyboardFocus (true) ? col::accent.darker (0.3f) : col::inkDim); g.drawEllipse (lamp, 1.2f);
            g.setColour (col::ink); g.setFont (bold (15.0f, 0.04f));
            g.drawText (b.getButtonText(), r.withTrimmedLeft (4.0f), juce::Justification::centredLeft);
        }
        void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& b) override
        {
            auto r = juce::Rectangle<int> (w, h).toFloat();
            g.setColour (col::screen); g.fillRoundedRectangle (r, 3.0f);
            if (b.isMouseOver (true) || b.hasKeyboardFocus (true)) { g.setColour (col::accent); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f); }
            juce::Path p; const float cx = (float) w - 13.0f, cy = (float) h * 0.5f;
            p.addTriangle (cx - 4.5f, cy - 2.5f, cx + 4.5f, cy - 2.5f, cx, cy + 3.5f);
            g.setColour (col::boneDim); g.fillPath (p);
        }
        void positionComboBoxText (juce::ComboBox& b, juce::Label& l) override
        {
            l.setBounds (8, 0, b.getWidth() - 30, b.getHeight());
            l.setFont (getComboBoxFont (b)); l.setColour (juce::Label::textColourId, col::bone); l.setBorderSize ({});
        }
        juce::Rectangle<int> getTooltipBounds (const juce::String& t, juce::Point<int> p, juce::Rectangle<int> area) override
        {
            const auto lay = tip (t); const int w = (int) lay.getWidth() + 18, h = (int) lay.getHeight() + 12;
            return juce::Rectangle<int> (p.x > area.getCentreX() ? p.x - w - 12 : p.x + 20, p.y > area.getCentreY() ? p.y - h - 8 : p.y + 14, w, h).constrainedWithin (area);
        }
        void drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h) override
        {
            g.fillAll (col::ink); tip (t).draw (g, juce::Rectangle<int> (w, h).toFloat().reduced (9, 6));
        }
    private:
        static juce::TextLayout tip (const juce::String& t)
        {
            juce::AttributedString s; s.append (t, medium (16.0f), col::bone); juce::TextLayout l; l.createLayoutWithBalancedLineLengths (s, 320.0f); return l;
        }
    };
}

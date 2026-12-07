#include "SpaceEditor.h"

SpaceContent::SpaceContent (GritSpaceProcessor& p) : proc (p)
{
    setupKnob (space,    "space",    "SPACE",     "One knob for how much space: turns the whole reverb + delay up or down together.");
    setupKnob (verb,     "verb",     "LEVEL",     "Reverb amount.");
    setupKnob (size,     "size",     "SIZE",      "Room size: small and tight to huge.");
    setupKnob (decay,    "decay",    "DECAY",     "How long the tail rings (seconds).");
    setupKnob (pre,      "predelay", "PRE-DELAY", "Gap before the reverb starts. More = the dry sound stays clear and punchy.");
    setupKnob (tone,     "tone",     "TONE",      "Dark (left) to bright (right) reverb.");
    setupKnob (lowcut,   "lowcut",   "LOW CUT",   "Nothing below this goes into the reverb/delay, so your 808 and kick stay dry and tight.");
    setupKnob (mod,      "mod",      "MOD",       "Slow movement in the tail: lush and less metallic.");
    setupKnob (delay,    "delay",    "LEVEL",     "Delay amount.");
    setupKnob (feedback, "feedback", "FEEDBACK",  "How many repeats.");
    setupKnob (dtone,    "dtone",    "TONE",      "Repeats get darker (left) or stay bright (right).");
    setupKnob (drive,    "ddrive",   "DRIVE",     "Tape-style saturation on the repeats: each echo gets dirtier.");
    setupKnob (duck,     "duck",     "DUCK",      "Reverb/delay back off while the beat hits and bloom in the gaps. Keeps it full but not muddy.");
    setupKnob (width,    "width",     "WIDTH",    "Stereo width of the effects only (the dry beat is untouched).");
    setupKnob (output,   "output",   "OUTPUT",    "Final level.");
    space.label.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    space.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);
    space.slider.setColour (juce::Slider::textBoxTextColourId, Colours::text);

    syncLabel.setText ("TIME", juce::dontSendNotification);
    syncLabel.setJustificationType (juce::Justification::centred);
    syncLabel.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    addAndMakeVisible (syncLabel);
    syncBox.addItemList (GritSpaceProcessor::syncNames(), 1);
    syncBox.setJustificationType (juce::Justification::centred);
    syncBox.setTooltip ("Delay time, locked to your FL Studio tempo.");
    addAndMakeVisible (syncBox);
    syncAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "sync", syncBox);

    pingButton.setTooltip ("Echoes bounce left-right.");
    addAndMakeVisible (pingButton);
    pingAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "pingpong", pingButton);

    safeButton.getProperties().set ("onColour", (int) Colours::good.getARGB());
    safeButton.setTooltip ("Soft-limits the output so adding space never pushes you over 0 dB.");
    addAndMakeVisible (safeButton);
    safeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "safe", safeButton);

    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetBox.addItem (proc.getProgramName (i), i + 1);
    presetBox.setJustificationType (juce::Justification::centredLeft);
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id > 0) proc.setCurrentProgram (id - 1);
    };
    addAndMakeVisible (presetBox);
}

void SpaceContent::setupKnob (Knob& k, const juce::String& id, const juce::String& name, const juce::String& tip)
{
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
    k.slider.setColour (juce::Slider::textBoxTextColourId, Colours::dim);
    k.slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    k.slider.setTooltip (tip);
    addAndMakeVisible (k.slider);
    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.slider);
    if (auto* param = proc.apvts.getParameter (id))
    {
        k.slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
        if (param->getLabel().isNotEmpty()) k.slider.setTextValueSuffix (" " + param->getLabel());
    }
    k.label.setText (name, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    k.label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (k.label);
}

void SpaceContent::paint (juce::Graphics& g)
{
    g.fillAll (Colours::bg);
    auto header = getLocalBounds().removeFromTop (54).toFloat();
    g.setColour (Colours::accent2);
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText ("GRIT SPACE", header.reduced (20, 0), juce::Justification::centredLeft);
    g.setColour (Colours::dim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("reverb + delay that keeps the low end clean   v1.0", header.reduced (20, 0).withTrimmedLeft (175),
                juce::Justification::centredLeft);
    g.setColour (Colours::edge);
    g.drawHorizontalLine (54, 0.0f, (float) getWidth());

    for (auto& s : sections)
    {
        auto r = s.area.toFloat();
        g.setColour (Colours::panel);  g.fillRoundedRectangle (r, 8.0f);
        g.setColour (Colours::edge);   g.drawRoundedRectangle (r, 8.0f, 1.0f);
        g.setColour (Colours::accent2);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (s.title, r.removeFromTop (22.0f).reduced (10.0f, 0.0f), juce::Justification::centredLeft);
    }

    // tempo / delay readout
    {
        g.setColour (Colours::text);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        auto r = infoArea.toFloat();
        g.drawText (juce::String (proc.hostBpm.load(), 1) + " BPM", r.removeFromTop (20.0f), juce::Justification::centred);
        g.setColour (Colours::dim);
        g.setFont (juce::FontOptions (11.5f));
        g.drawText (juce::String (juce::roundToInt (proc.delayMs.load())) + " ms per repeat", r.removeFromTop (16.0f), juce::Justification::centred);
    }

    // meters
    auto inner = meterArea.toFloat();
    const float gap = 6.0f, barW = (inner.getWidth() - 3 * gap) / 4.0f;
    auto bar = [&] (int idx, float norm, juce::Colour c, const juce::String& lbl, bool fromTop)
    {
        auto b = juce::Rectangle<float> (inner.getX() + idx * (barW + gap), inner.getY(), barW, inner.getHeight() - 14.0f);
        g.setColour (Colours::bg); g.fillRoundedRectangle (b, 3.0f);
        norm = juce::jlimit (0.0f, 1.0f, norm);
        g.setColour (c);
        g.fillRoundedRectangle (fromTop ? b.withHeight (b.getHeight() * norm) : b.withTrimmedTop (b.getHeight() * (1.0f - norm)), 3.0f);
        g.setColour (Colours::dim);
        g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
        g.drawText (lbl, b.withY (b.getBottom() + 2.0f).withHeight (12.0f).expanded (8.0f, 0.0f), juce::Justification::centred);
    };
    auto dbNorm = [] (float lin) { return juce::jmap (juce::jlimit (-48.0f, 0.0f, juce::Decibels::gainToDecibels (lin, -100.0f)), -48.0f, 0.0f, 0.0f, 1.0f); };
    bar (0, duckDisp / 15.0f, Colours::accent2, "DUCK", true);
    bar (1, dbNorm (wetDisp), Colours::accent, "WET", false);
    bar (2, dbNorm (outL), Colours::good, "L", false);
    bar (3, dbNorm (outR), Colours::good, "R", false);
}

void SpaceContent::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop (54);
    presetBox.setBounds (header.removeFromRight (240).reduced (12, 13));
    safeButton.setBounds (header.removeFromRight (80).reduced (4, 13));

    area.reduce (12, 12);
    sections.clear();
    auto place = [] (Knob& k, juce::Rectangle<int> r)
    {
        r = r.withSizeKeepingCentre (std::min (r.getWidth(), 90), r.getHeight());
        k.label.setBounds (r.removeFromTop (16));
        k.slider.setBounds (r);
    };
    auto section = [this] (juce::Rectangle<int>& row, int w, const juce::String& title)
    {
        auto r = row.removeFromLeft (w);
        row.removeFromLeft (10);
        sections.push_back ({ title, r });
        return r.reduced (6).withTrimmedTop (18);
    };

    auto top = area.removeFromTop (area.getHeight() / 2 - 4).withTrimmedBottom (5);
    auto bottom = area.withTrimmedTop (5);

    {
        auto row = top;
        auto sp = section (row, 330, "SPACE  -  ONE KNOB");
        meterArea = sp.removeFromRight (120).reduced (6, 4);
        auto knobArea = sp.reduced (4);
        space.label.setBounds (knobArea.removeFromTop (22));
        space.slider.setBounds (knobArea);

        auto dl = section (row, row.getWidth(), "DELAY  (TEMPO-SYNCED)");
        place (delay,    dl.removeFromLeft (92));
        place (feedback, dl.removeFromLeft (92));
        place (dtone,    dl.removeFromLeft (92));
        place (drive,    dl.removeFromLeft (92));
        auto col = dl.removeFromLeft (130);
        syncLabel.setBounds (col.getX(), col.getY() + 2, col.getWidth(), 16);
        syncBox.setBounds (col.getX() + 6, col.getY() + 22, col.getWidth() - 12, 28);
        pingButton.setBounds (col.getX() + 6, col.getY() + 62, col.getWidth() - 12, 28);
        infoArea = col.withTrimmedTop (104).withHeight (40);
    }
    {
        auto row = bottom;
        auto rv = section (row, 92 * 7 + 12, "REVERB");
        for (auto* k : { &verb, &size, &decay, &pre, &tone, &lowcut, &mod })
            place (*k, rv.removeFromLeft (92));
        auto mx = section (row, row.getWidth(), "MIX");
        const int third = mx.getWidth() / 3;
        place (duck,   mx.removeFromLeft (third));
        place (width,  mx.removeFromLeft (third));
        place (output, mx);
    }
}

void SpaceContent::tick()
{
    duckDisp = std::max (proc.meterDuckDb.load(), duckDisp * 0.85f);
    wetDisp  = std::max (proc.meterWet.load(), wetDisp * 0.85f);
    outL = std::max (proc.meterOutL.load(), outL * 0.85f);
    outR = std::max (proc.meterOutR.load(), outR * 0.85f);
    if (! presetBox.isPopupActive())
    {
        auto txt = proc.getProgramName (proc.getCurrentProgram());
        if (proc.isPresetModified()) txt << " *";
        if (presetBox.getText() != txt) presetBox.setText (txt, juce::dontSendNotification);
    }
    repaint (meterArea);
    repaint (infoArea);
}

//==============================================================================
GritSpaceEditor::GritSpaceEditor (GritSpaceProcessor& p) : AudioProcessorEditor (p), proc (p), content (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (content);
    const int w = proc.uiWidth.load() > 0 ? proc.uiWidth.load() : SpaceContent::designW; // read before limits clamp the size
    setResizable (true, true);
    setResizeLimits (SpaceContent::designW * 2 / 3, SpaceContent::designH * 2 / 3, SpaceContent::designW * 2, SpaceContent::designH * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) SpaceContent::designW / SpaceContent::designH);
    setSize (w, w * SpaceContent::designH / SpaceContent::designW);
    startTimerHz (30);
}

GritSpaceEditor::~GritSpaceEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void GritSpaceEditor::resized()
{
    content.setBounds (0, 0, SpaceContent::designW, SpaceContent::designH);
    content.setTransform (juce::AffineTransform::scale ((float) getWidth() / SpaceContent::designW));
    proc.uiWidth.store (getWidth());
}

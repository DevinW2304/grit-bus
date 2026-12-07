#include "PluginEditor.h"

//==============================================================================
SpectrumView::SpectrumView (GritBusProcessor& p) : proc (p)
{
    levels.fill (-120.0f);
    setInterceptsMouseClicks (false, false);
}

void SpectrumView::update()
{
    auto& fifo = proc.analyzerFifo;
    const int ready = fifo.getNumReady();
    if (ready <= 0) return;

    int s1, z1, s2, z2;
    fifo.prepareToRead (ready, s1, z1, s2, z2);
    auto pushRange = [this] (int start, int size)
    {
        for (int i = 0; i < size; ++i)
        {
            ring[(size_t) ringPos] = proc.analyzerData[(size_t) (start + i)];
            ringPos = (ringPos + 1) % fftSize;
        }
    };
    pushRange (s1, z1);
    pushRange (s2, z2);
    fifo.finishedRead (z1 + z2);

    for (int i = 0; i < fftSize; ++i)
        fftData[(size_t) i] = ring[(size_t) ((ringPos + i) % fftSize)];
    std::fill (fftData.begin() + fftSize, fftData.end(), 0.0f);
    window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
    fft.performFrequencyOnlyForwardTransform (fftData.data(), true);

    const float sr = (float) proc.getCurrentSampleRate();
    const float norm = 4.0f / (float) fftSize; // Hann window coherent gain 0.5, one-sided spectrum
    for (int b = 1; b < fftSize / 2; ++b)
    {
        const float freq = b * sr / (float) fftSize;
        // +4.5 dB/octave tilt (around 1 kHz) so a balanced mix reads roughly flat
        const float tilt = 4.5f * std::log2 (std::max (freq, 1.0f) / 1000.0f);
        const float db = juce::Decibels::gainToDecibels (fftData[(size_t) b] * norm, -120.0f) + tilt;
        auto& lv = levels[(size_t) b];
        lv = db > lv ? db : lv + (db - lv) * 0.12f; // fast rise, slow fall
    }
    hasData = true;
    repaint();
}

void SpectrumView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colours::bg);
    g.fillRoundedRectangle (r, 6.0f);

    const float minF = 20.0f, maxF = 20000.0f, topDb = 0.0f, botDb = -72.0f;
    auto xFor = [&] (float f) { return r.getX() + r.getWidth() * std::log (f / minF) / std::log (maxF / minF); };
    auto yFor = [&] (float db) { return juce::jmap (juce::jlimit (botDb, topDb, db), botDb, topDb, r.getBottom(), r.getY()); };

    // mono-bass / sub zone
    g.setColour (Colours::accent.withAlpha (0.07f));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (r.getX(), r.getY(), xFor (120.0f), r.getBottom()));
    g.setColour (Colours::accent.withAlpha (0.5f));
    g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    g.drawText ("808 / SUB", juce::Rectangle<float> (r.getX() + 4.0f, r.getY() + 3.0f, 80.0f, 12.0f), juce::Justification::left);

    g.setFont (juce::FontOptions (9.5f));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = xFor (f);
        g.setColour (Colours::edge.withAlpha (0.7f));
        g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
        g.setColour (Colours::dim);
        const juce::String lbl = f >= 1000.0f ? juce::String ((int) (f / 1000.0f)) + "k" : juce::String ((int) f);
        g.drawText (lbl, juce::Rectangle<float> (x + 2.0f, r.getBottom() - 13.0f, 30.0f, 12.0f), juce::Justification::left);
    }
    for (float db : { -12.0f, -24.0f, -36.0f, -48.0f, -60.0f })
    {
        g.setColour (Colours::edge.withAlpha (0.35f));
        g.drawHorizontalLine ((int) yFor (db), r.getX(), r.getRight());
    }

    if (! hasData) return;

    const float sr = (float) proc.getCurrentSampleRate();
    juce::Path line;
    bool started = false;
    float lastX = -10.0f;
    for (int b = 1; b < fftSize / 2; ++b)
    {
        const float f = b * sr / (float) fftSize;
        if (f < minF) continue;
        if (f > maxF) break;
        const float x = xFor (f);
        if (x - lastX < 1.5f && started) continue; // thin out the dense top end
        const float y = yFor (levels[(size_t) b]);
        if (! started) { line.startNewSubPath (x, y); started = true; }
        else line.lineTo (x, y);
        lastX = x;
    }
    if (! started) return;

    juce::Path fill (line);
    fill.lineTo (lastX, r.getBottom());
    fill.lineTo (xFor (minF), r.getBottom());
    fill.closeSubPath();
    g.setGradientFill (juce::ColourGradient (Colours::accent.withAlpha (0.35f), 0.0f, r.getY(),
                                             Colours::accent.withAlpha (0.02f), 0.0f, r.getBottom(), false));
    g.fillPath (fill);
    g.setColour (Colours::accent2);
    g.strokePath (line, juce::PathStrokeType (1.4f));
}

//==============================================================================
GritContent::GritContent (GritBusProcessor& p) : proc (p), spectrum (p)
{
    addAndMakeVisible (spectrum);

    setupKnob (input,   "input",     "INPUT",     "Gain into the chain. Lower it if everything is clipping too hard.");
    setupKnob (sub,     "sub",       "SUB",       "Low shelf at 60 Hz (up to +9 dB). More 808 weight.");
    setupKnob (mud,     "mud",       "MUD CUT",   "Dip at 280 Hz (up to -6 dB). Clears boxiness so distortion stays clean.");
    setupKnob (bass,    "bassdrive", "808 DRIVE", "Distorts only the low end (<150 Hz). Adds harmonics so 808s are heard on phones and laptops.");
    setupKnob (drive,   "drive",     "DRIVE",     "Full-mix saturation (up to +30 dB, level compensated).");
    setupKnob (mix,     "mix",       "MIX",       "Blend of clean vs. driven signal.");
    setupKnob (punch,   "punch",     "PUNCH",     "Brings back the attack of kicks and snares that distortion squashes.");
    setupKnob (glue,    "glue",      "GLUE",      "One-knob bus compressor. Ignores the sub so 808s don't pump the mix.");
    setupKnob (air,     "air",       "AIR",       "High shelf at 9 kHz (up to +6 dB).");
    setupKnob (width,   "width",     "WIDTH",     "Stereo width above 120 Hz. 100% = unchanged.");
    setupKnob (clip,    "clip",      "CLIP",      "Push into the soft clipper (up to +12 dB). Your loudness knob.");
    setupKnob (ceiling, "ceiling",   "CEILING",   "Maximum output peak.");
    setupKnob (output,  "output",    "OUTPUT",    "Final trim after the clipper.");

    // ---- ONE KNOB page ----
    setupKnob (thumpKnob, "thump", "THUMP", "One knob for weight and impact: kick/808 hits, punch and extra clipper drive. 0% = off (dry), 100% = full.");
    setupKnob (dirtKnob,  "dirt",  "DIRT",  "One knob for distortion: growl on the low end, bite on everything above. 0% = off (dry), 100% = full.");
    for (auto* k : { &thumpKnob, &dirtKnob })
    {
        k->label.setFont (juce::FontOptions (20.0f, juce::Font::bold));
        k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 22);
        k->slider.setColour (juce::Slider::textBoxTextColourId, Colours::text);
    }
    auto setupDesc = [this] (juce::Label& l, const juce::String& txt)
    {
        l.setText (txt, juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centredTop);
        l.setFont (juce::FontOptions (12.0f));
        l.setColour (juce::Label::textColourId, Colours::dim);
        l.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (l);
    };
    setupDesc (thumpDesc, "Kick + 808 weight, transient punch and loudness.\nWorks on top of the MAIN page settings.");
    setupDesc (dirtDesc,  "Low-end growl + mid-range bite, level-matched.\nWorks on top of the MAIN page settings.");

    for (auto* b : { &tabMain, &tabMacro })
    {
        b->setRadioGroupId (1);
        b->setClickingTogglesState (true);
        b->getProperties().set ("onColour", (int) Colours::text.getARGB());
        addAndMakeVisible (*b);
    }
    tabMain.onClick  = [this] { if (tabMain.getToggleState())  setPage (0); };
    tabMacro.onClick = [this] { if (tabMacro.getToggleState()) setPage (1); };
    tabMacro.setTooltip ("Two big macro knobs: THUMP and DIRT.");

    modeLabel.setText ("MODE", juce::dontSendNotification);
    modeLabel.setJustificationType (juce::Justification::centred);
    modeLabel.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    addAndMakeVisible (modeLabel);
    modeBox.addItemList ({ "Warm", "Grit", "Crush" }, 1);
    modeBox.setJustificationType (juce::Justification::centred);
    modeBox.setTooltip ("Warm = smooth tape. Grit = thick, asymmetric. Crush = hard and aggressive.");
    addAndMakeVisible (modeBox);
    modeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "mode", modeBox);

    addAndMakeVisible (monoBassButton);
    monoBassButton.setTooltip ("Keeps everything under 120 Hz centered. Leave on for 808s.");
    monoAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "monobass", monoBassButton);

    compareButton.getProperties().set ("onColour", (int) Colours::accent2.getARGB());
    compareButton.setTooltip ("Hear the original, unprocessed audio (latency-aligned) to check you're actually improving it.");
    addAndMakeVisible (compareButton);
    compareButton.setClickingTogglesState (true);
    compareButton.onClick = [this] { proc.compareOn.store (compareButton.getToggleState()); repaint(); };

    matchButton.getProperties().set ("onColour", (int) Colours::good.getARGB());
    matchButton.setTooltip ("Turns the processed sound down to the original's loudness, so A/B judges tone, not volume. Turn OFF before exporting.");
    addAndMakeVisible (matchButton);
    matchButton.setClickingTogglesState (true);
    matchButton.onClick = [this] { proc.matchOn.store (matchButton.getToggleState()); };

    listenBox.addItemList ({ "Listen: Stereo", "Listen: Mono", "Listen: Phone", "Listen: Sub only" }, 1);
    listenBox.setSelectedId (proc.listenMode.load() + 1, juce::dontSendNotification);
    listenBox.setJustificationType (juce::Justification::centred);
    listenBox.setTooltip ("Check your mix like a listener would: Mono, a phone speaker, or just the sub. Monitoring only. Set back to Stereo before exporting.");
    listenBox.onChange = [this] { proc.listenMode.store (std::max (0, listenBox.getSelectedId() - 1)); };
    addAndMakeVisible (listenBox);

    clipStyleLabel.setText ("STYLE", juce::dontSendNotification);
    clipStyleLabel.setJustificationType (juce::Justification::centred);
    clipStyleLabel.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    addAndMakeVisible (clipStyleLabel);
    clipStyleBox.addItemList ({ "Soft", "Hard" }, 1);
    clipStyleBox.setJustificationType (juce::Justification::centred);
    clipStyleBox.setTooltip ("Soft = rounded, more forgiving. Hard = brickwall clip: louder and more aggressive, the classic slammed type-beat sound.");
    addAndMakeVisible (clipStyleBox);
    clipStyleAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "clipstyle", clipStyleBox);

    monitorBanner.setJustificationType (juce::Justification::centred);
    monitorBanner.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    monitorBanner.setColour (juce::Label::backgroundColourId, Colours::accent2);
    monitorBanner.setColour (juce::Label::textColourId, juce::Colours::black);
    monitorBanner.setInterceptsMouseClicks (false, false);
    addChildComponent (monitorBanner);

    presetBox.setJustificationType (juce::Justification::centredLeft);
    presetBox.setTooltip ("Factory and your own presets. Choose 'Save current as...' to keep your sound.");
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id == 0) return;
        if (id == saveId)          { promptSavePreset(); }
        else if (id == folderId)   { auto f = GritBusProcessor::getUserPresetFolder(); f.createDirectory(); f.revealToUser(); }
        else if (id >= userIdBase) { proc.loadUserPreset (presetBox.getItemText (presetBox.indexOfItemId (id))); }
        else                       { proc.setCurrentProgram (id - 1); }
        presetBox.setText (presetDisplayText(), juce::dontSendNotification);
    };
    rebuildPresetMenu();
    addAndMakeVisible (presetBox);

    for (auto* k : { &input, &sub, &mud, &bass, &drive, &mix, &punch, &glue, &air, &width, &clip, &ceiling, &output })
    {
        mainPage.push_back (&k->slider);
        mainPage.push_back (&k->label);
    }
    for (juce::Component* c : { (juce::Component*) &modeBox, (juce::Component*) &modeLabel, (juce::Component*) &monoBassButton,
                                (juce::Component*) &clipStyleBox, (juce::Component*) &clipStyleLabel })
        mainPage.push_back (c);
    for (juce::Component* c : { (juce::Component*) &thumpKnob.slider, (juce::Component*) &thumpKnob.label, (juce::Component*) &thumpDesc,
                                (juce::Component*) &dirtKnob.slider,  (juce::Component*) &dirtKnob.label,  (juce::Component*) &dirtDesc })
        macroPage.push_back (c);
    setPage (proc.uiPage.load());
}

void GritContent::setPage (int page)
{
    page = juce::jlimit (0, 1, page);
    proc.uiPage.store (page);
    for (auto* c : mainPage)  c->setVisible (page == 0);
    for (auto* c : macroPage) c->setVisible (page == 1);
    tabMain.setToggleState (page == 0, juce::dontSendNotification);
    tabMacro.setToggleState (page == 1, juce::dontSendNotification);
    repaint();
}

void GritContent::rebuildPresetMenu()
{
    presetBox.clear (juce::dontSendNotification);
    presetBox.addSectionHeading ("Factory");
    for (int i = 0; i < proc.getNumFactoryPresets(); ++i)
        presetBox.addItem (proc.getProgramName (i), i + 1);
    const auto user = proc.getUserPresetNames();
    if (! user.isEmpty())
    {
        presetBox.addSeparator();
        presetBox.addSectionHeading ("Yours");
        for (int i = 0; i < user.size(); ++i)
            presetBox.addItem (user[i], userIdBase + i);
    }
    presetBox.addSeparator();
    presetBox.addItem ("Save current as...", saveId);
    presetBox.addItem ("Open preset folder", folderId);
    presetBox.setText (presetDisplayText(), juce::dontSendNotification);
}

juce::String GritContent::presetDisplayText() const
{
    auto name = proc.getUserPresetName();
    if (name.isEmpty()) name = proc.getProgramName (proc.getCurrentProgram());
    return proc.isPresetModified() ? name + " *" : name;
}

void GritContent::promptSavePreset()
{
    auto* w = new juce::AlertWindow ("Save preset", "Name your preset:", juce::MessageBoxIconType::NoIcon, this);
    auto suggestion = proc.getUserPresetName();
    if (suggestion.isEmpty()) suggestion = "My " + proc.getProgramName (proc.getCurrentProgram());
    w->addTextEditor ("name", suggestion);
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<GritContent> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
    {
        if (safe == nullptr) return;
        if (result == 1)
        {
            const auto name = w->getTextEditorContents ("name");
            if (! safe->proc.saveUserPreset (name))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't save",
                    "Couldn't write to " + GritBusProcessor::getUserPresetFolder().getFullPathName());
        }
        safe->rebuildPresetMenu();
    }), true);
}

void GritContent::setupKnob (Knob& k, const juce::String& paramId, const juce::String& name, const juce::String& tip)
{
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
    k.slider.setColour (juce::Slider::textBoxTextColourId, Colours::dim);
    k.slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                  juce::MathConstants<float>::pi * 2.75f, true);
    k.slider.setTooltip (tip);
    addAndMakeVisible (k.slider);
    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, paramId, k.slider);
    if (auto* param = proc.apvts.getParameter (paramId))
    {
        k.slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
        if (param->getLabel().isNotEmpty()) k.slider.setTextValueSuffix (" " + param->getLabel());
    }

    k.label.setText (name, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    k.label.setColour (juce::Label::textColourId, Colours::text);
    k.label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (k.label);
}

void GritContent::paint (juce::Graphics& g)
{
    g.fillAll (Colours::bg);

    auto header = getLocalBounds().removeFromTop (54).toFloat();
    g.setColour (Colours::accent);
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText ("GRIT BUS", header.reduced (20, 0), juce::Justification::centredLeft);
    g.setColour (Colours::dim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("v1.3", juce::Rectangle<float> (20.0f, 40.0f, 60.0f, 12.0f), juce::Justification::centredLeft);
    g.setColour (Colours::edge);
    g.drawHorizontalLine (54, 0.0f, (float) getWidth());

    auto drawPanel = [&] (juce::Rectangle<int> area, const juce::String& title)
    {
        auto r = area.toFloat();
        g.setColour (Colours::panel);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (Colours::edge);
        g.drawRoundedRectangle (r, 8.0f, 1.0f);
        g.setColour (Colours::accent);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (title, r.removeFromTop (22.0f).reduced (10.0f, 0.0f), juce::Justification::centredLeft);
    };

    const int page = proc.uiPage.load();
    for (auto& s : sections)
        if (s.page == page) drawPanel (s.area, s.title);

    if (page == 1)
    {
        // activity glow behind the macro knobs
        auto glow = [&] (juce::Rectangle<int> a, float amount, juce::Colour c)
        {
            if (a.isEmpty() || amount < 0.01f) return;
            auto r = a.toFloat();
            g.setGradientFill (juce::ColourGradient (c.withAlpha (juce::jlimit (0.0f, 0.55f, amount)), r.getCentreX(), r.getCentreY(),
                                                     c.withAlpha (0.0f), r.getCentreX(), r.getY(), true));
            g.fillEllipse (r);
        };
        glow (thumpGlowArea, thumpGlow, Colours::accent2);
        glow (dirtGlowArea, dirtGlow, Colours::accent);
    }
    drawPanel (spectrumArea, "SPECTRUM (OUTPUT)");
    drawPanel (loudArea, "LOUDNESS");
    drawPanel (meterArea, "METERS");

    // ---- loudness readout ----
    {
        auto r = loudArea.toFloat().reduced (10.0f).withTrimmedTop (16.0f);
        const float lufs = proc.loudOut.lufs.load();
        g.setColour (Colours::text);
        g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
        g.drawText (lufs <= -69.0f ? "--" : juce::String (lufs, 1), r.removeFromTop (34.0f), juce::Justification::centred);
        g.setColour (Colours::dim);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText ("LUFS (3s)", r.removeFromTop (14.0f), juce::Justification::centred);
        r.removeFromTop (2.0f);
        const float pkDb = juce::Decibels::gainToDecibels (peakHold, -100.0f);
        g.setColour (pkDb > -0.05f ? Colours::accent : Colours::text);
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText (pkDb <= -99.0f ? "--" : juce::String (pkDb, 1) + " dB", r.removeFromTop (20.0f), juce::Justification::centred);
        g.setColour (Colours::dim);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText ("PEAK", r.removeFromTop (12.0f), juce::Justification::centred);
        // phase correlation: +1 = mono-safe, 0 = very wide, below 0 = parts cancel in mono
        r.removeFromTop (3.0f);
        auto bar = r.removeFromTop (7.0f).reduced (4.0f, 0.0f);
        g.setColour (Colours::bg);
        g.fillRoundedRectangle (bar, 3.0f);
        const float cx = bar.getCentreX();
        const float vx = juce::jmap (corrDisplay, -1.0f, 1.0f, bar.getX(), bar.getRight());
        g.setColour (corrDisplay < 0.0f ? Colours::accent : Colours::good);
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (std::min (cx, vx), bar.getY(), std::max (cx, vx), bar.getBottom()));
        g.setColour (Colours::dim);
        g.drawVerticalLine ((int) cx, bar.getY() - 2.0f, bar.getBottom() + 2.0f);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText ("PHASE", r.removeFromTop (13.0f).translated (0.0f, 1.0f), juce::Justification::centred);
    }

    // ---- bar meters ----
    auto inner = meterArea.toFloat().reduced (10.0f).withTrimmedTop (16.0f).withTrimmedBottom (18.0f);
    const int bars = 5;
    const float gap = 5.0f;
    const float barW = (inner.getWidth() - (bars - 1) * gap) / bars;
    auto drawBar = [&] (int idx, float norm, juce::Colour c, const juce::String& lbl, bool fromTop)
    {
        auto bar = juce::Rectangle<float> (inner.getX() + idx * (barW + gap), inner.getY(), barW, inner.getHeight());
        g.setColour (Colours::bg);
        g.fillRoundedRectangle (bar, 3.0f);
        norm = juce::jlimit (0.0f, 1.0f, norm);
        auto fill = fromTop ? bar.withHeight (bar.getHeight() * norm)
                            : bar.withTrimmedTop (bar.getHeight() * (1.0f - norm));
        g.setColour (c);
        g.fillRoundedRectangle (fill, 3.0f);
        g.setColour (Colours::dim);
        g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
        g.drawText (lbl, bar.withY (bar.getBottom() + 3.0f).withHeight (12.0f).expanded (8.0f, 0.0f), juce::Justification::centred);
    };
    auto dbNorm = [] (float lin) { return juce::jmap (juce::jlimit (-48.0f, 0.0f, juce::Decibels::gainToDecibels (lin, -100.0f)), -48.0f, 0.0f, 0.0f, 1.0f); };

    drawBar (0, punchDisplay / 9.0f, Colours::good, "PNCH", false);
    drawBar (1, grDisplay / 12.0f, Colours::accent2, "GR", true);
    drawBar (2, clipDisplay / 12.0f, Colours::accent, "CLIP", true);
    drawBar (3, dbNorm (outL), Colours::good, "L", false);
    drawBar (4, dbNorm (outR), Colours::good, "R", false);
}

void GritContent::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop (54);
    presetBox.setBounds (header.removeFromRight (230).reduced (12, 13));
    matchButton.setBounds (header.removeFromRight (116).reduced (4, 13));
    compareButton.setBounds (header.removeFromRight (150).reduced (4, 13));
    listenBox.setBounds (header.removeFromRight (136).reduced (4, 13));
    tabMain.setBounds (162, 13, 62, 28);
    tabMacro.setBounds (226, 13, 88, 28);

    area.reduce (12, 12);
    auto specRow = area.removeFromTop (140);
    loudArea = specRow.removeFromRight (120);
    specRow.removeFromRight (10);
    spectrumArea = specRow;
    spectrum.setBounds (spectrumArea.reduced (8).withTrimmedTop (16));
    monitorBanner.setBounds (spectrumArea.getRight() - 8 - 330, spectrumArea.getY() + 3, 330, 18);
    area.removeFromTop (10);

    meterArea = area.removeFromRight (120);
    area.removeFromRight (10);

    sections.clear();

    // ---- ONE KNOB page: two big panels over the same area as the knob rows ----
    {
        auto m = area;
        auto left = m.removeFromLeft ((m.getWidth() - 10) / 2);
        m.removeFromLeft (10);
        auto right = m;
        auto layoutMacro = [this] (juce::Rectangle<int> panel, Knob& k, juce::Label& desc, juce::Rectangle<int>& glowArea, const juce::String& title)
        {
            sections.push_back ({ title, panel, 1 });
            auto r = panel.reduced (14).withTrimmedTop (16);
            desc.setBounds (r.removeFromBottom (40));
            k.label.setBounds (r.removeFromTop (26));
            auto knobArea = r.withSizeKeepingCentre (std::min (r.getWidth(), r.getHeight() + 30) - 20, r.getHeight());
            k.slider.setBounds (knobArea);
            const int d = std::min (knobArea.getWidth(), knobArea.getHeight() - 22) + 40;
            glowArea = juce::Rectangle<int> (d, d).withCentre ({ knobArea.getCentreX(), knobArea.getY() + (knobArea.getHeight() - 22) / 2 });
        };
        layoutMacro (left,  thumpKnob, thumpDesc, thumpGlowArea, "THUMP  -  PUNCH / CLIP");
        layoutMacro (right, dirtKnob,  dirtDesc,  dirtGlowArea,  "DIRT  -  DISTORTION");
    }

    auto top = area.removeFromTop (area.getHeight() / 2).withTrimmedBottom (5);
    auto bottom = area.withTrimmedTop (5);
    auto placeKnob = [] (Knob& k, juce::Rectangle<int> r)
    {
        r = r.withSizeKeepingCentre (std::min (r.getWidth(), 90), r.getHeight());
        k.label.setBounds (r.removeFromTop (16));
        k.slider.setBounds (r);
    };
    auto makeSection = [this] (juce::Rectangle<int>& row, int w, const juce::String& title)
    {
        auto r = row.removeFromLeft (w);
        row.removeFromLeft (10);
        sections.push_back ({ title, r });
        return r.reduced (6).withTrimmedTop (18);
    };

    const int knobW = 90;

    // Top row: LOW END | DIRT | DYNAMICS
    {
        auto row = top;
        auto low = makeSection (row, knobW * 3 + 12, "LOW END");
        placeKnob (sub,  low.removeFromLeft (knobW));
        placeKnob (mud,  low.removeFromLeft (knobW));
        placeKnob (bass, low.removeFromLeft (knobW));

        auto dirt = makeSection (row, knobW * 3 + 12, "DIRT");
        placeKnob (drive, dirt.removeFromLeft (knobW));
        placeKnob (mix,   dirt.removeFromLeft (knobW));
        auto modeCol = dirt.removeFromLeft (knobW);
        const int cy = modeCol.getCentreY();
        modeLabel.setBounds (modeCol.getX(), cy - 34, modeCol.getWidth(), 16);
        modeBox.setBounds (modeCol.getX() + 4, cy - 14, modeCol.getWidth() - 8, 28);

        auto dyn = makeSection (row, row.getWidth(), "DYNAMICS");
        const int half = dyn.getWidth() / 2;
        placeKnob (punch, dyn.removeFromLeft (half));
        placeKnob (glue,  dyn);
    }

    // Bottom row: GAIN | TOP & STEREO | LOUD
    {
        auto row = bottom;
        auto io = makeSection (row, knobW * 2 + 12, "GAIN");
        placeKnob (input,  io.removeFromLeft (knobW));
        placeKnob (output, io.removeFromLeft (knobW));

        auto topSec = makeSection (row, knobW * 3 + 12, "TOP & STEREO");
        placeKnob (air,   topSec.removeFromLeft (knobW));
        placeKnob (width, topSec.removeFromLeft (knobW));
        auto monoCol = topSec.removeFromLeft (knobW);
        monoBassButton.setBounds (monoCol.withSizeKeepingCentre (knobW - 6, 28));

        auto loud = makeSection (row, row.getWidth(), "LOUD");
        const int third = loud.getWidth() / 3;
        placeKnob (clip, loud.removeFromLeft (third));
        auto styleCol = loud.removeFromLeft (third);
        const int cy = styleCol.getCentreY();
        clipStyleLabel.setBounds (styleCol.getX(), cy - 34, styleCol.getWidth(), 16);
        clipStyleBox.setBounds (styleCol.getX() + 6, cy - 14, styleCol.getWidth() - 12, 28);
        placeKnob (ceiling, loud);
    }
}

void GritContent::tick()
{
    grDisplay    = std::max (proc.meterGainReductionDb.load(), grDisplay * 0.85f);
    clipDisplay  = std::max (proc.meterClipDb.load(), clipDisplay * 0.85f);
    punchDisplay = std::max (proc.meterPunchDb.load(), punchDisplay * 0.8f);
    outL = std::max (proc.meterOutL.load(), outL * 0.85f);
    outR = std::max (proc.meterOutR.load(), outR * 0.85f);

    const float pk = std::max (outL, outR);
    if (pk >= peakHold) { peakHold = pk; peakHoldTicks = 60; }
    else if (--peakHoldTicks <= 0) peakHold = std::max (pk, peakHold * 0.9f);

    corrDisplay += 0.3f * (proc.meterCorrelation.load() - corrDisplay);
    if (proc.uiPage.load() == 1)
    {
        thumpGlow = std::max (proc.meterThumpDb.load() / 14.0f, thumpGlow * 0.85f);
        dirtGlow  = std::max (std::min (1.0f, proc.meterDirtActivity.load() * 3.0f), dirtGlow * 0.85f);
        repaint (thumpGlowArea.getUnion (dirtGlowArea));
    }

    if (! presetBox.isPopupActive())
    {
        const auto txt = presetDisplayText();
        if (presetBox.getText() != txt) presetBox.setText (txt, juce::dontSendNotification);
    }

    // keep monitoring controls in sync (e.g. after the window was closed and reopened)
    compareButton.setToggleState (proc.compareOn.load(), juce::dontSendNotification);
    matchButton.setToggleState (proc.matchOn.load(), juce::dontSendNotification);
    if (listenBox.getSelectedId() != proc.listenMode.load() + 1)
        listenBox.setSelectedId (proc.listenMode.load() + 1, juce::dontSendNotification);

    if (proc.isMonitoring())
    {
        juce::StringArray parts;
        if (proc.compareOn.load()) parts.add ("HEARING ORIGINAL");
        if (proc.matchOn.load())   parts.add ("MATCH " + juce::String (proc.meterMatchDb.load(), 1) + " dB");
        if (proc.listenMode.load() != GritBusProcessor::listenStereo) parts.add (listenBox.getText().fromFirstOccurrenceOf (": ", false, false).toUpperCase());
        monitorBanner.setText (parts.joinIntoString (" / ") + "  -  turn off before export", juce::dontSendNotification);
        monitorBanner.setVisible (true);
    }
    else monitorBanner.setVisible (false);

    spectrum.update();
    repaint (meterArea);
    repaint (loudArea);
}

//==============================================================================
GritBusEditor::GritBusEditor (GritBusProcessor& p) : AudioProcessorEditor (p), proc (p), content (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (content);

    const int w = proc.uiWidth.load() > 0 ? proc.uiWidth.load() : GritContent::designW; // read before limits clamp the size
    setResizable (true, true);
    setResizeLimits (GritContent::designW * 2 / 3, GritContent::designH * 2 / 3,
                     GritContent::designW * 2, GritContent::designH * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) GritContent::designW / GritContent::designH);

    setSize (w, w * GritContent::designH / GritContent::designW);
    startTimerHz (30);
}

GritBusEditor::~GritBusEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void GritBusEditor::resized()
{
    const float scale = (float) getWidth() / (float) GritContent::designW;
    content.setBounds (0, 0, GritContent::designW, GritContent::designH);
    content.setTransform (juce::AffineTransform::scale (scale));
    proc.uiWidth.store (getWidth());
}

void GritBusEditor::timerCallback() { content.tick(); }

#include "RiotEditor.h"

using Proc = GritRiotProcessor;
using namespace riot;

namespace
{
    juce::String laneId (int l, const char* suffix) { return juce::String (Proc::lane (l).id) + suffix; }
    // Effects where neighbouring steps join into one longer move
    bool joins (int l) { return l == Proc::reverse || l == Proc::tape || l == Proc::half || l == Proc::filter; }
    juce::String letter (int i) { return juce::String::charToString ((juce::juce_wchar) ('A' + i)); }
}

//============================================================================== screen
juce::Rectangle<float> RiotScreen::cell (int row, int s) const
{ return juce::Rectangle<float> ((float) nameW + s * cellW(), (float) (gridTop + row * rowH), cellW(), (float) rowH).reduced (1.5f, 2.0f); }

juce::Rectangle<int> RiotScreen::tool (int row, int which) const
{
    const int y = gridTop + row * rowH;
    return which == 0 ? juce::Rectangle<int> (26, y, 26, rowH) : juce::Rectangle<int> (width - toolW + 8 + (which - 1) * 32, y, 30, rowH);
}

void RiotScreen::paint (juce::Graphics& g)
{
    g.setColour (col::screen); g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
    const int pat = proc.shownPattern(), playing = proc.playingPattern.load() == pat ? proc.playingStep.load() : -1;
    const int len = (int) proc.param ("length"), sel = proc.uiLane.load();

    // ---- waveform: what came in (pale, up), what went out (orange, down) ----
    const float mid = (float) waveH * 0.5f + 2.0f, half = (float) waveH * 0.5f - 6.0f, bw = cellW() / (float) Proc::binsPerStep;
    g.setColour (col::screenLine); g.fillRect ((float) nameW, mid - 0.5f, cellW() * 16.0f, 1.0f);
    for (int i = 0; i < len * Proc::binsPerStep; ++i)
    {
        const float x = (float) nameW + (float) i * bw;
        const float a = std::pow (juce::jlimit (0.0f, 1.0f, proc.waveIn[(size_t) i].load()), 0.8f) * half, b = std::pow (juce::jlimit (0.0f, 1.0f, proc.waveOut[(size_t) i].load()), 0.8f) * half;
        g.setColour (col::boneDim); g.fillRect (x, mid - 1.0f - a, bw - 1.0f, a);
        g.setColour (col::accent);  g.fillRect (x, mid + 1.0f, bw - 1.0f, b);
    }
    g.setFont (bold (13.0f, 0.06f));
    g.setColour (col::boneDim); g.drawText ("IN", 28, (int) mid - 16, 60, 15, juce::Justification::centredLeft);
    g.setColour (col::accent.brighter (0.25f)); g.drawText ("OUT", 28, (int) mid + 1, 60, 15, juce::Justification::centredLeft);
    g.setColour (col::boneDim); g.setFont (mono (13.0f));
    g.drawText (juce::String (proc.hostBpm.load(), 1) + " BPM", 62, (int) mid - 8, 98, 16, juce::Justification::centredRight);

    for (int s = 0; s < Proc::numSteps; ++s)
    {
        auto c = cell (0, s);
        const bool now = s == playing && s < len;
        g.setFont (mono (12.0f));
        g.setColour (now ? col::accent.brighter (0.25f) : s % 4 == 0 ? col::bone : col::boneDim.withAlpha (s < len ? 0.75f : 0.3f));
        g.drawText (juce::String (s + 1), c.withY ((float) waveH).withHeight ((float) numH), juce::Justification::centred);
    }

    // ---- rows ----
    for (int row = 0; row < Proc::numLanes; ++row)
    {
        const int l = proc.laneAt (row), y = gridTop + row * rowH;
        const bool on = proc.param (laneId (l, "_on")) > 0.5f, selected = l == sel, locked = proc.param (laneId (l, "_lock")) > 0.5f;
        if (selected) { g.setColour (col::cell); g.fillRect (0, y, nameW - 4, rowH); g.setColour (col::accent); g.fillRect (0, y, 4, rowH); }
        const auto text = ! on ? col::boneDim.withAlpha (0.55f) : col::bone;

        // grip, lamp, name
        g.setColour (row == hoverRow ? col::boneDim : col::screenLine.brighter (0.25f));
        for (int d = -1; d <= 1; ++d) g.fillRect (12.0f, (float) y + rowH * 0.5f - 0.75f + (float) d * 4.0f, 9.0f, 1.5f);
        auto lamp = tool (row, 0).toFloat().withSizeKeepingCentre (9.0f, 9.0f);
        g.setColour (! on ? col::cellBeat : selected ? col::accent : col::bone); g.fillEllipse (lamp);
        if (! on) { g.setColour (col::boneDim); g.drawEllipse (lamp, 1.0f); }
        g.setColour (text); g.setFont (bold (18.0f, 0.03f));
        g.drawText (Proc::lane (l).name, 58, y, nameW - 62, rowH, juce::Justification::centredLeft);

        // cells
        for (int s = 0; s < Proc::numSteps; ++s)
        {
            auto r = cell (row, s);
            const bool inUse = s < len;
            g.setColour ((s / 4) % 2 == 0 ? col::cellBeat : col::cell);
            if (! inUse) g.setColour (col::cell.withAlpha (0.35f));
            g.fillRect (r);
        }
        for (int s = 0; s < Proc::numSteps; ++s)
        {
            auto r = cell (row, s);
            const bool inUse = s < len;
            const float v = proc.getStep (pat, l, s);
            if (v <= 0.001f) continue;
            auto fill = r.withTrimmedTop (r.getHeight() * (1.0f - v));
            if (joins (l) && s + 1 < Proc::numSteps && proc.getStep (pat, l, s + 1) > 0.001f) fill.setRight (fill.getRight() + 4.0f);
            auto c = selected ? col::accent : col::bone;
            if (! on || ! inUse) c = col::boneDim.withAlpha (0.35f);
            else if (s != playing && ! selected) c = c.withMultipliedBrightness (0.80f);
            else if (s == playing) c = c.brighter (selected ? 0.55f : 0.3f);
            g.setColour (c); g.fillRect (fill);
        }

        // dice and lock
        auto dice = tool (row, 1).toFloat().withSizeKeepingCentre (14.0f, 14.0f);
        g.setColour (row == hoverRow ? col::bone : col::boneDim.withAlpha (0.7f));
        g.drawRoundedRectangle (dice, 3.0f, 1.3f);
        for (auto p : { juce::Point<float> (0.28f, 0.28f), { 0.5f, 0.5f }, { 0.72f, 0.72f } }) g.fillEllipse (juce::Rectangle<float> (2.8f, 2.8f).withCentre (dice.getRelativePoint (p.x, p.y)));
        auto lock = tool (row, 2).toFloat().withSizeKeepingCentre (12.0f, 15.0f);
        g.setColour (locked ? col::accent : row == hoverRow ? col::bone : col::boneDim.withAlpha (0.7f));
        juce::Path shackle; const float cx = lock.getCentreX() + (locked ? 0.0f : 3.0f);
        shackle.addCentredArc (cx, lock.getY() + 5.5f, 3.5f, 4.0f, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
        shackle.lineTo (cx + 3.5f, lock.getY() + 7.5f);
        g.strokePath (shackle, juce::PathStrokeType (1.4f));
        if (locked) g.fillRect (lock.withTrimmedTop (7.0f)); else g.drawRect (lock.withTrimmedTop (7.0f), 1.3f);
    }

    if (playing >= 0 && playing < len) // playhead
    {
        auto top = cell (0, playing);
        g.setColour (col::bone.withAlpha (0.85f));
        g.drawRect (juce::Rectangle<float> (top.getX() - 1.0f, (float) gridTop, top.getWidth() + 2.0f, (float) (rowH * Proc::numLanes)), 1.2f);
    }
    if (drag == Drag::name && dropRow >= 0 && dropRow != dragRow)
    {
        g.setColour (col::accent);
        g.fillRect (0, gridTop + (dropRow > dragRow ? dropRow + 1 : dropRow) * rowH - 1, width, 3);
    }
}

void RiotScreen::mouseMove (const juce::MouseEvent& e)
{
    const int r = rowAt (e.position.y);
    setMouseCursor (r < 0 ? juce::MouseCursor::NormalCursor : e.x < 24 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::PointingHandCursor);
    if (r != hoverRow) { hoverRow = r; repaint(); }
}

juce::String RiotScreen::getTooltip()
{
    const auto p = getMouseXYRelative();
    const int r = rowAt ((float) p.y);
    if (r < 0) return p.y < waveH ? "Your beat going in (pale, top) and coming out (orange, bottom), so you can see which hits each step catches." : "";
    if (tool (r, 0).contains (p)) return "Switch this effect on or off.";
    if (tool (r, 1).contains (p)) return "Random steps for this effect only.";
    if (tool (r, 2).contains (p)) return "Lock: the big Random buttons leave this effect alone.";
    if (p.x < nameW) return "Click to show its knobs. Drag up or down to change where it sits in the chain; sound passes through from top to bottom.";
    return drag == Drag::none ? "Click: on or off.  Drag up or down: how hard it hits.  Drag sideways: paint.  Right-click: erase." : "";
}

void RiotScreen::mouseDown (const juce::MouseEvent& e)
{
    drag = Drag::none;
    const int row = rowAt (e.position.y);
    if (row < 0) return;
    const int l = proc.laneAt (row);
    auto flip = [&] (const char* what) { proc.pushUndo(); proc.setParam (laneId (l, what), proc.param (laneId (l, what)) > 0.5f ? 0.0f : 1.0f); };
    proc.uiLane.store (l);
    if (onSelect) onSelect();
    const auto p = e.getPosition();
    if (tool (row, 0).contains (p)) flip ("_on");
    else if (tool (row, 1).contains (p)) proc.randomiseSteps (l);
    else if (tool (row, 2).contains (p)) flip ("_lock");
    else if (p.x < nameW) { drag = Drag::name; dragRow = dropRow = row; }
    else if (p.x < width - toolW)
    {
        proc.pushUndo();
        drag = Drag::cells; painted = false;
        dragLane = l; dragStep = stepAt (e.position.x); dragPattern = proc.shownPattern(); // stay on this pattern even if playback moves on
        startValue = proc.getStep (dragPattern, l, dragStep);
        wasOn = startValue > 0.001f;
        erasing = e.mods.isPopupMenu();
        if (erasing) proc.setStep (dragPattern, l, dragStep, 0.0f);
        else if (! wasOn) { startValue = brush = 1.0f; proc.setStep (dragPattern, l, dragStep, 1.0f); }
        else brush = startValue;
    }
    repaint();
}

void RiotScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::name)
    {
        dropRow = juce::jlimit (0, Proc::numLanes - 1, (int) std::floor ((e.position.y - (float) gridTop) / (float) rowH));
        repaint();
        return;
    }
    if (drag != Drag::cells) return;
    const int s = stepAt (e.position.x);
    if (s != dragStep || painted) // sideways: paint every step passed over
    {
        for (int k = std::min (s, dragStep); k <= std::max (s, dragStep); ++k) proc.setStep (dragPattern, dragLane, k, erasing ? 0.0f : brush);
        dragStep = s; painted = true;
    }
    else if (! erasing && std::abs (e.getDistanceFromDragStartY()) > 3) // up/down: height
    {
        brush = juce::jlimit (0.1f, 1.0f, startValue - (float) e.getDistanceFromDragStartY() / 60.0f);
        proc.setStep (dragPattern, dragLane, dragStep, brush);
    }
    repaint();
}

void RiotScreen::mouseUp (const juce::MouseEvent& e)
{
    if (drag == Drag::name && dropRow != dragRow) { proc.pushUndo(); proc.moveLane (dragRow, dropRow); }
    if (drag == Drag::cells)
    {
        if (! erasing && ! painted && wasOn && std::abs (e.getDistanceFromDragStartY()) <= 3)
            proc.setStep (dragPattern, dragLane, dragStep, 0.0f); // plain click on a lit step switches it off
        proc.patternEdited();
    }
    drag = Drag::none;
    repaint();
}

void RiotScreen::tick()
{
    repaint (0, 0, width, waveH);
    juce::uint32 h = 17;
    auto add = [&h] (float v) { h = h * 31u + (juce::uint32) juce::roundToInt (v * 1000.0f); };
    const int pat = proc.shownPattern();
    add ((float) pat); add (proc.param ("length")); add ((float) proc.uiLane.load()); add ((float) proc.playingPattern.load());
    for (int row = 0; row < Proc::numLanes; ++row)
    {
        const int l = proc.laneAt (row);
        add ((float) l); add (proc.param (laneId (l, "_on"))); add (proc.param (laneId (l, "_lock")));
        for (int s = 0; s < Proc::numSteps; ++s) add (proc.getStep (pat, l, s));
    }
    const int play = proc.playingStep.load();
    if (h != lastHash || play != lastPlay) { lastHash = h; lastPlay = play; repaint(); }
}

//============================================================================== graph
void RiotGraph::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (col::screen); g.fillRoundedRectangle (b, 4.0f);
    auto r = b.reduced (12.0f, 12.0f);
    const int l = proc.uiLane.load();
    float k[3] {};
    for (int i = 0; i < Proc::lane (l).knobs; ++i) k[i] = proc.param (laneId (l, "_") + juce::String (i + 1));
    const float mix = proc.param (laneId (l, "_mix")) * 0.01f, pi = juce::MathConstants<float>::pi;
    const float X = r.getX(), W = r.getWidth(), mid = r.getCentreY(), H = r.getHeight() * 0.5f;

    auto curve = [&] (std::function<float (float)> f, juce::Colour c, float w) // f: 0..1 -> -1..1
    {
        juce::Path p;
        for (float x = 0; x <= W; x += 0.5f) { const float y = mid - juce::jlimit (-1.05f, 1.05f, f (x / W)) * H; if (x == 0) p.startNewSubPath (X, y); else p.lineTo (X + x, y); }
        g.setColour (c); g.strokePath (p, juce::PathStrokeType (w));
    };
    auto burst = [&] (float x0, float w, float amp, float cycles, juce::Colour c, bool backwards) // a decaying hit
    {
        juce::Path p; bool first = true;
        for (float x = 0; x <= w; x += 0.5f)
        {
            const float t = (backwards ? w - x : x) / std::max (1.0f, w), y = mid - std::sin (t * cycles * 2.0f * pi) * std::exp (-t * 2.6f) * amp * H;
            if (first) p.startNewSubPath (X + x0 + x, y); else p.lineTo (X + x0 + x, y); first = false;
        }
        g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.6f));
    };
    const auto ghost = col::boneDim.withAlpha (0.45f), hot = col::accent.interpolatedWith (ghost, (1.0f - mix) * 0.7f);
    g.setColour (col::screenLine); g.fillRect (X, mid - 0.5f, W, 1.0f);

    switch (l)
    {
        case Proc::stutter:
        {
            const int n = juce::roundToInt (k[0]); const float w = W / (float) n;
            for (int i = 0; i < n; ++i) burst ((float) i * w, w * 0.94f, 0.95f * std::pow (1.0f - 0.6f * k[1] * 0.01f, (float) i),
                                               juce::jlimit (0.5f, 14.0f, 4.0f * std::exp2 (juce::jlimit (-24.0f, 24.0f, k[2] * (float) i) / 12.0f)), i ? hot : col::bone, false);
            break;
        }
        case Proc::reverse:
            burst (0, W * 0.48f, 0.9f, 6, ghost, false);
            curve ([&] (float x) { if (x < 0.52f) return 0.0f; const float t = (1.0f - x) / 0.48f; return std::sin (t * 12.0f * pi) * std::exp (-t * 2.6f) * 0.9f * (1.0f - k[1] * 0.01f * t); }, hot, 1.6f);
            break;
        case Proc::tape:
        {
            double ph = 0; juce::Path p; const float time = std::max (0.05f, k[0] * 0.01f), ex = 0.4f + 0.026f * k[1];
            for (float x = 0; x <= W; x += 0.5f)
            {
                const float q = std::min (1.0f, x / W / time), speed = std::pow (1.0f - q, ex); ph += speed * 0.5 / W * 14.0;
                const float y = mid - std::sin ((float) ph * 2.0f * pi) * std::min (1.0f, speed * 8.0f) * 0.75f * H;
                if (x == 0) p.startNewSubPath (X, y); else p.lineTo (X + x, y);
            }
            g.setColour (hot); g.strokePath (p, juce::PathStrokeType (1.6f));
            curve ([&] (float x) { return -1.0f + 2.0f * std::pow (1.0f - std::min (1.0f, x / time), ex); }, col::bone.withAlpha (0.7f), 1.2f);
            break;
        }
        case Proc::half:
        case Proc::pitch:
        {
            const float ratio = l == Proc::half ? k[0] * 0.01f : std::exp2 (k[0] / 12.0f);
            curve ([&] (float x) { return std::sin (x * 8.0f * pi) * 0.75f; }, ghost, 1.2f);
            curve ([&] (float x) { return std::sin (x * 8.0f * pi * ratio) * 0.75f; }, hot, 1.8f);
            break;
        }
        case Proc::crush:
        {
            const float lv = std::exp2 (std::min (6.0f, k[0] * 0.55f) - 1.0f), hold = juce::jlimit (0.008f, 0.11f, 0.2f / k[1]); // exaggerated so it reads at this size
            curve ([] (float x) { return std::sin (x * 3.0f * juce::MathConstants<float>::pi) * 0.85f; }, ghost, 1.2f);
            curve ([&] (float x) { const float h = std::floor (x / hold) * hold; return std::round (std::sin (h * 3.0f * pi) * 0.85f * lv) / lv; }, hot, 1.8f);
            break;
        }
        case Proc::wreck:
        {
            const float d = std::min (14.0f, std::pow (10.0f, k[0] / 20.0f)), f = k[1] * 0.01f;
            curve ([] (float x) { return std::sin (x * 3.0f * juce::MathConstants<float>::pi) * 0.85f; }, ghost, 1.2f);
            curve ([&] (float x) { const float u = std::sin (x * 3.0f * pi) * d; return 0.85f * ((1.0f - f) * std::tanh (u) + f * std::sin (0.5f * pi * u)); }, hot, 1.8f);
            break;
        }
        case Proc::filter:
        {
            auto resp = [&] (float amt) { return [&, amt] (float x)
            {
                const bool hp = k[0] > 0; const float hz = 30.0f * std::pow (600.0f, x);
                const float fc = hp ? 30.0f * std::pow (200.0f, amt) : 18000.0f * std::pow (1.0f / 120.0f, amt), q = 1.414f * std::pow (0.09f, k[1] * 0.01f), w = hz / fc;
                const float mag = (hp ? w * w : 1.0f) / std::sqrt ((1 - w * w) * (1 - w * w) + q * q * w * w) / (1.0f + 0.006f * k[1]);
                return juce::jlimit (-1.0f, 1.0f, 0.25f + juce::Decibels::gainToDecibels (mag, -60.0f) / 28.0f);
            }; };
            const float amt = std::abs (k[0]) * 0.01f;
            if (k[2] > 1.0f) for (float t : { 0.0f, 0.33f, 0.66f }) curve (resp (amt * (1.0f - k[2] * 0.01f * (1.0f - t))), ghost, 1.0f);
            curve (resp (amt), hot, 1.8f);
            break;
        }
        case Proc::gate:
        {
            const int n = juce::roundToInt (k[0]); const float len = k[1] * 0.01f, sm = 0.002f + 0.12f * std::pow (k[2] * 0.01f, 2.0f);
            float gain = 1.0f, last = 0.0f;
            curve ([] (float x) { return std::sin (x * 34.0f * juce::MathConstants<float>::pi) * 0.8f; }, ghost, 1.0f);
            curve ([&] (float x) { const float p = x * (float) n, tgt = p - std::floor (p) < len ? 1.0f : 1.0f - mix; gain = tgt + std::exp (-(x - last) / sm) * (gain - tgt); last = x;
                                   return std::sin (x * 34.0f * pi) * 0.8f * gain; }, col::accent, 1.6f);
            break;
        }
        case Proc::echo:
        {
            static constexpr float gap[] = { 0.10f, 0.15f, 0.21f, 0.27f, 0.36f };
            const float w = gap[juce::jlimit (0, 4, juce::roundToInt (k[0]))] * W; float a = 1.0f;
            for (int i = 0; (float) i * w < W - 4.0f; ++i) { burst ((float) i * w, std::min (w * 0.9f, W - (float) i * w), 0.95f * (i ? a * (0.35f + 0.65f * mix) : 1.0f), 4, i ? hot : col::bone, false); if (i) a *= std::max (0.03f, k[1] * 0.01f); }
            break;
        }
        default: break;
    }
}

//============================================================================== everything around it
RiotContent::RiotContent (GritRiotProcessor& p) : proc (p), screen (p), graph (p)
{
    addAndMakeVisible (screen);
    addAndMakeVisible (graph);
    screen.onSelect = [this] { selectLane (proc.uiLane.load()); };

    for (int i = 0; i < Proc::numPatterns; ++i)
    {
        patternButtons[i].setButtonText (letter (i));
        setupButton (patternButtons[i], "Pattern " + letter (i) + ". You can automate \"Pattern\" in FL Studio to switch during the song.", [this, i] { proc.selectPattern (i); });
    }
    auto combo = [this] (juce::ComboBox& c, const juce::StringArray& items, const juce::String& tip, const char* id, std::unique_ptr<APVTS::ComboBoxAttachment>& att)
    {
        c.addItemList (items, 1); c.setTooltip (tip); addAndMakeVisible (c);
        att = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, id, c);
    };
    combo (chainBox, Proc::chainNames(), "Play patterns one after another. A A A B gives you a fill every fourth bar; A B C D gives you a 64-step pattern.", "chain", chainAtt);
    combo (rateBox, Proc::rateNames(), "How long each step is, locked to your FL Studio tempo. T = triplet.", "rate", rateAtt);
    auto toggle = [this] (juce::ToggleButton& t, const juce::String& tip, const char* id, std::unique_ptr<APVTS::ButtonAttachment>& att)
    { t.setTooltip (tip); addAndMakeVisible (t); att = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, id, t); };
    toggle (follow, "While a chain plays, the screen shows the pattern you're hearing. Turn off to edit one while another plays.", "follow", followAtt);
    toggle (safe, "Soft-limits the output so it never goes over 0 dB.", "safe", safeAtt);

    setupKnob (length, "How many steps before the pattern repeats. Drag sideways.", true);  bind (length, "length", "STEPS");
    setupKnob (swing,  "Pushes every second step late. Drag sideways.", true);              bind (swing, "swing", "SWING");
    setupKnob (chaos,  "How wild the Random buttons get.");                                 bind (chaos, "chaos", "CHAOS");
    setupKnob (low,    "Everything below this skips the effects, so your 808 and kick stay solid. All the way left = off."); bind (low, "lowsafe", "LOW SAFE");
    setupKnob (mix,    "Blend between the original and the riot.");                         bind (mix, "mix", "DRY / WET");
    setupKnob (output, "Final level.");                                                     bind (output, "output", "OUTPUT");
    for (auto& k : lane) setupKnob (k, {});

    setupButton (presetButton, "Choose a preset. Presets replace all four patterns; Undo brings yours back.", [this] { showPresetMenu(); });
    setupButton (prev, "Previous preset", [this] { stepPreset (-1); });
    setupButton (next, "Next preset", [this] { stepPreset (1); });
    setupButton (save, "Save everything as your own preset (kept in Documents, Grit Riot, Presets).", [this] { savePreset(); });
    setupButton (undo, "Undo the last edit, Random or preset.", [this] { proc.undo(); });
    setupButton (redo, "Redo", [this] { proc.redo(); });
    setupButton (clear, "Empty this pattern.", [this] { proc.clearPattern(); });
    setupButton (copy, "Copy this pattern into another slot.", [this]
    {
        juce::PopupMenu m; m.setLookAndFeel (&getLookAndFeel());
        const int from = proc.shownPattern();
        for (int i = 0; i < Proc::numPatterns; ++i) if (i != from) m.addItem (letter (from) + " to " + letter (i), [this, from, i] { proc.copyPattern (from, i); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (copy));
    });
    setupButton (randSteps, "New random steps for every unlocked effect.", [this] { proc.randomiseSteps(); }, true);
    setupButton (randKnobs, "New random knob settings for every unlocked effect.", [this] { proc.randomiseKnobs(); }, true);
    selectLane (proc.uiLane.load());
}

void RiotContent::setupKnob (Knob& k, const juce::String& tip, bool field)
{
    k.slider.setSliderStyle (field ? juce::Slider::LinearBar : juce::Slider::RotaryHorizontalVerticalDrag);
    if (! field) k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 92, 20);
    k.slider.setColour (juce::Slider::textBoxTextColourId, field ? col::bone : col::ink);
    k.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k.slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    k.slider.setTooltip (tip);
    k.slider.onDragStart = [this] { proc.pushUndo(); };
    addAndMakeVisible (k.slider);
}

void RiotContent::bind (Knob& k, const juce::String& id, const juce::String& name)
{
    k.attachment.reset();
    k.name = name;
    k.attachment = std::make_unique<APVTS::SliderAttachment> (proc.apvts, id, k.slider);
    if (auto* prm = proc.apvts.getParameter (id)) k.slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    k.slider.updateText();
}

void RiotContent::selectLane (int l)
{
    if (l == shownLane) return;
    shownLane = l;
    const auto& s = Proc::lane (l);
    for (int i = 0; i < 3; ++i)
    {
        lane[i].slider.setVisible (i < s.knobs);
        if (i < s.knobs) bind (lane[i], laneId (l, "_") + juce::String (i + 1), s.k[i].name); else { lane[i].attachment.reset(); lane[i].name = {}; }
    }
    bind (lane[3], laneId (l, "_mix"), "MIX");
    lane[3].slider.setTooltip ("How much of this effect is blended in.");
    repaint();
}

void RiotContent::setupButton (juce::TextButton& b, const juce::String& tip, std::function<void()> fn, bool primary)
{
    b.setTooltip (tip);
    b.onClick = [this, fn] { fn(); tick(); };
    b.getProperties().set ("primary", primary);
    addAndMakeVisible (b);
}

void RiotContent::showPresetMenu()
{
    juce::PopupMenu m; m.setLookAndFeel (&getLookAndFeel());
    juce::String group;
    for (int i = 0; i < Proc::numPresets(); ++i)
    {
        if (Proc::presetGroup (i) != group) { group = Proc::presetGroup (i); if (group.isEmpty()) m.addSeparator(); else m.addSectionHeader (group); }
        m.addItem (Proc::presetName (i), true, Proc::presetName (i) == proc.presetLabel, [this, i] { proc.loadPreset (i); tick(); });
    }
    const auto mine = Proc::userPresets();
    if (! mine.isEmpty()) m.addColumnBreak();
    if (! mine.isEmpty()) m.addSectionHeader ("Yours");
    for (auto& f : mine) m.addItem (f.getFileNameWithoutExtension(), true, f.getFileNameWithoutExtension() == proc.presetLabel, [this, f] { proc.loadUserPreset (f); tick(); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (presetButton).withMinimumWidth (presetButton.getWidth()));
}

void RiotContent::stepPreset (int delta)
{
    const auto mine = Proc::userPresets();
    const int total = Proc::numPresets() + mine.size();
    int now = -1;
    for (int i = 0; i < total; ++i)
        if ((i < Proc::numPresets() ? Proc::presetName (i) : mine[i - Proc::numPresets()].getFileNameWithoutExtension()) == proc.presetLabel) now = i;
    const int to = now < 0 ? 0 : (now + delta + total) % total;
    if (to < Proc::numPresets()) proc.loadPreset (to); else proc.loadUserPreset (mine[to - Proc::numPresets()]);
}

void RiotContent::savePreset()
{
    dialog = std::make_unique<juce::AlertWindow> ("Save preset", "Name it:", juce::MessageBoxIconType::NoIcon, this);
    dialog->setLookAndFeel (&getLookAndFeel());
    dialog->addTextEditor ("name", {});
    dialog->addButton ("SAVE", 1, juce::KeyPress (juce::KeyPress::returnKey));
    dialog->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<RiotContent> self (this);
    dialog->enterModalState (true, juce::ModalCallbackFunction::create ([self] (int result)
    {
        if (self == nullptr || self->dialog == nullptr) return;
        const auto name = self->dialog->getTextEditorContents ("name");
        self->dialog->setVisible (false);
        if (result == 1 && name.trim().isNotEmpty() && ! self->proc.saveUserPreset (name))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't save",
                "Grit Riot couldn't write to " + Proc::userPresetFolder().getFullPathName() + ". Check that your Documents folder allows it.");
        self->tick();
    }), false);
}

void RiotContent::paint (juce::Graphics& g)
{
    g.fillAll (col::face);
    g.setColour (col::ink);
    g.setFont (bold (38.0f, -0.005f));
    g.drawText ("GRIT RIOT", 20, 8, 200, 44, juce::Justification::centredLeft);

    auto print = [&g] (const juce::String& t, juce::Rectangle<int> r, juce::Justification j) { g.setColour (col::inkDim); g.setFont (bold (14.0f, 0.06f)); g.drawText (t, r, j); };
    for (auto* k : { &length, &swing }) print (k->name, k->slider.getBounds().translated (-52, 0).withWidth (46), juce::Justification::centredRight);
    print ("RATE", rateBox.getBounds().translated (-46, 0).withWidth (40), juce::Justification::centredRight);
    print ("CHAIN", chainBox.getBounds().translated (-52, 0).withWidth (46), juce::Justification::centredRight);

    // selected effect
    const auto& s = Proc::lane (proc.uiLane.load());
    const int y = screen.getBottom() + 14;
    g.setColour (col::ink); g.setFont (bold (30.0f));
    g.drawText (s.name, 20, y, 230, 32, juce::Justification::centredLeft);
    g.setColour (col::inkDim); g.setFont (medium (17.0f));
    g.drawFittedText (s.tip, 20, y + 36, 222, 84, juce::Justification::topLeft, 4, 1.0f);
    g.setColour (col::line);
    g.fillRect (854, y, 1, designH - y - 18);
    print ("RANDOM", randSteps.getBounds().translated (-76, 0).withWidth (68), juce::Justification::centredRight);

    for (auto* k : { &lane[0], &lane[1], &lane[2], &lane[3], &chaos, &low, &mix, &output })
        if (k->name.isNotEmpty())
        {
            g.setColour (col::ink); g.setFont (bold (15.0f, 0.05f));
            g.drawText (k->name, k->slider.getBounds().translated (0, -18).withHeight (18).expanded (10, 0), juce::Justification::centred);
        }

    // output meter
    auto m = meterArea.toFloat();
    for (float v : { outL, outR })
    {
        auto bar = m.removeFromTop (7.0f); m.removeFromTop (2.0f);
        const float db = juce::Decibels::gainToDecibels (v, -60.0f);
        const int segs = 24, lit = juce::roundToInt (juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f) * segs);
        for (int i = 0; i < segs; ++i)
        {
            g.setColour (i < lit ? (i >= segs - 2 ? col::accent : col::ink) : col::line.withAlpha (0.55f));
            g.fillRect (bar.getX() + (float) i * bar.getWidth() / segs, bar.getY(), bar.getWidth() / segs - 1.5f, bar.getHeight());
        }
    }
}

void RiotContent::resized()
{
    prev.setBounds (420, 14, 30, 32); presetButton.setBounds (454, 14, 260, 32); next.setBounds (718, 14, 30, 32); save.setBounds (756, 14, 58, 32);
    safe.setBounds (940, 14, 66, 32);

    int x = 20; const int ty = 60, th = 28;
    for (auto& b : patternButtons) { b.setBounds (x, ty, 34, th); x += 37; }
    chainBox.setBounds (228, ty, 104, th); follow.setBounds (342, ty, 82, th);
    rateBox.setBounds (482, ty, 84, th); length.slider.setBounds (630, ty, 58, th); swing.slider.setBounds (754, ty, 66, th);
    x = 900; for (auto* b : { &copy, &clear, &undo, &redo }) { b->setBounds (x, ty, 62, th); x += 66; }

    screen.setBounds (20, 100, RiotScreen::width, RiotScreen::height);
    const int y = screen.getBottom() + 14, ky = y + 24, kh = 122;
    graph.setBounds (258, y + 2, 206, designH - y - 20);
    x = 474; for (auto& k : lane) { k.slider.setBounds (x, ky, 92, kh); x += 94; }
    x = 862; 
    chaos.slider.setBounds (x, ky, 72, 96); 
    low.slider.setBounds (x + 76, ky, 72, 96); mix.slider.setBounds (x + 152, ky, 72, 96); output.slider.setBounds (x + 228, ky, 72, 96);
    randSteps.setBounds (946, designH - 48, 104, 30); randKnobs.setBounds (1056, designH - 48, 104, 30);
}

void RiotContent::tick()
{
    screen.tick();
    if (proc.uiLane.load() != shownLane) selectLane (proc.uiLane.load());
    const int pat = proc.shownPattern();
    if (pat != shownPattern)
    {
        shownPattern = pat;
        for (int i = 0; i < Proc::numPatterns; ++i) patternButtons[i].setToggleState (i == pat, juce::dontSendNotification);
    }
    follow.setEnabled ((int) proc.param ("chain") > 0); follow.setAlpha (follow.isEnabled() ? 1.0f : 0.4f);
    undo.setEnabled (proc.canUndo()); redo.setEnabled (proc.canRedo());
    presetButton.setButtonText (proc.presetLabel.isEmpty() ? "Presets" : proc.presetLabel);
    outL = std::max (proc.meterL.load(), outL * 0.85f); outR = std::max (proc.meterR.load(), outR * 0.85f);
    repaint (meterArea);
    graph.repaint();
}

//==============================================================================
GritRiotEditor::GritRiotEditor (GritRiotProcessor& p) : AudioProcessorEditor (p), proc (p), content (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (content);
    const int w = proc.uiWidth.load() > 0 ? proc.uiWidth.load() : RiotContent::designW; // read before limits clamp the size
    setResizable (true, true);
    setResizeLimits (RiotContent::designW * 2 / 3, RiotContent::designH * 2 / 3, RiotContent::designW * 2, RiotContent::designH * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) RiotContent::designW / RiotContent::designH);
    setSize (w, w * RiotContent::designH / RiotContent::designW);
    content.tick();
    startTimerHz (30);
}

GritRiotEditor::~GritRiotEditor() { stopTimer(); setLookAndFeel (nullptr); }

void GritRiotEditor::resized()
{
    content.setBounds (0, 0, RiotContent::designW, RiotContent::designH);
    content.setTransform (juce::AffineTransform::scale ((float) getWidth() / RiotContent::designW));
    proc.uiWidth.store (getWidth());
}

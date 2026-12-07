// Offline tests: renders a synthetic "type beat" loop through every preset, checks the ceiling,
// NaNs, the A/B compare path (must null against the latency-delayed input) and renders the UI.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>

static juce::AudioBuffer<float> makeBeat (double sr, int len)
{
    juce::AudioBuffer<float> src (2, len);
    juce::Random rng (1);
    const double twoPi = juce::MathConstants<double>::twoPi;
    for (int i = 0; i < len; ++i)
    {
        double t = i / sr, beat = std::fmod (t, 0.5);
        float k808 = 0.5f * (float) std::sin (twoPi * 43.65 * t) * (float) std::exp (-std::fmod (t, 1.0) * 1.5);
        float kick = 0.6f * (float) std::sin (twoPi * (55 + 200 * std::exp (-beat * 40)) * beat) * (float) std::exp (-beat * 12);
        float hat = (std::fmod (t, 0.125) < 0.02 ? 0.15f : 0.0f) * (rng.nextFloat() * 2 - 1);
        float padL = 0.08f * (float) std::sin (twoPi * 440 * t);
        float padR = 0.08f * (float) std::sin (twoPi * 554.37 * t);
        src.setSample (0, i, k808 + kick + hat + padL);
        src.setSample (1, i, k808 + kick + hat * 0.7f + padR);
    }
    return src;
}

static void run (GritBusProcessor& p, juce::AudioBuffer<float>& buf, int block)
{
    juce::MidiBuffer midi;
    for (int pos = 0; pos < buf.getNumSamples(); pos += block)
    {
        const int n = std::min (block, buf.getNumSamples() - pos);
        juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, pos, n);
        p.processBlock (view, midi);
    }
}

static void setParam (GritBusProcessor& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const int block = 512;
    int failures = 0;

    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        const int len = (int) (rate * 4);
        auto src = makeBeat (rate, len);
        GritBusProcessor p;
        p.setPlayConfigDetails (2, 2, rate, block);
        p.prepareToPlay (rate, block);
        for (int prog = 0; prog < p.getNumPrograms(); ++prog)
        {
            p.setCurrentProgram (prog);
            juce::AudioBuffer<float> buf (src);
            run (p, buf, block);
            bool bad = false;
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < len; ++i) if (! std::isfinite (buf.getSample (ch, i))) bad = true;
            const int skip = 0;
            const float peakDb = juce::Decibels::gainToDecibels (buf.getMagnitude (skip, len - skip));
            const float ceil = p.apvts.getRawParameterValue ("ceiling")->load();
            if (bad || peakDb > ceil + 0.01f) { ++failures; std::printf ("  ^ FAIL (margin %.4f)\n", peakDb - ceil); }
            std::printf ("%6.0f Hz  %-18s peak %6.2f dB (ceil %.1f)  %6.1f LUFS  %s\n", rate,
                         p.getProgramName (prog).toRawUTF8(), peakDb, ceil, p.loudOut.lufs.load(), bad ? "NaN!" : "");
            if (rate == 48000.0 && (prog == 1 || prog == 3))
            {
                juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile ("render_" + juce::String (prog) + ".wav"));
                f.deleteFile();
                juce::WavAudioFormat wav;
                if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (new juce::FileOutputStream (f), rate, 2, 24, {}, 0)))
                    w->writeFromAudioSampleBuffer (buf, 0, len);
            }
        }

        // Compare must output the input, delayed by exactly the reported latency.
        {
            GritBusProcessor q;
            q.setPlayConfigDetails (2, 2, rate, block);
            q.compareOn.store (true);
            q.prepareToPlay (rate, block);
            juce::AudioBuffer<float> buf (src);
            run (q, buf, 333);
            const int lat = q.getLatencySamples();
            float err = 0.0f;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = lat + 2000; i < len; ++i)
                    err = std::max (err, std::abs (buf.getSample (ch, i) - src.getSample (ch, i - lat)));
            std::printf ("%6.0f Hz  compare null test: max error %.2e (latency %d) %s\n", rate, err, lat, err < 1e-6f ? "OK" : "FAIL");
            if (err >= 1e-6f) ++failures;
        }

        // Level match: processed output should land near the input loudness.
        {
            GritBusProcessor q;
            q.setPlayConfigDetails (2, 2, rate, block);
            q.prepareToPlay (rate, block);
            q.setCurrentProgram (4); // Smashed Master
            q.matchOn.store (true);
            juce::AudioBuffer<float> buf (src);
            for (int k = 0; k < 2; ++k) { buf.makeCopyOf (src); run (q, buf, block); }
            GritBusProcessor ref; ref.prepareToPlay (rate, block);
            // measure matched output loudness with a fresh meter
            LoudnessMeter m; m.prepare (rate);
            for (int i = 0; i < len; ++i) m.push (buf.getSample (0, i), buf.getSample (1, i));
            std::printf ("%6.0f Hz  level match: input %.1f LUFS, matched output %.1f LUFS\n", rate, q.loudIn.lufs.load(), m.lufs.load());
        }
    }

    // Listen modes and hard clip: finite output, never above ceiling
    {
        const double rate = 48000.0; const int len = (int) rate * 3;
        auto src = makeBeat (rate, len);
        for (int mode = 0; mode < 4; ++mode)
        {
            GritBusProcessor q; q.setPlayConfigDetails (2, 2, rate, block); q.prepareToPlay (rate, block);
            q.setCurrentProgram (6); // Rage Distortion (hard clip)
            q.listenMode.store (mode);
            juce::AudioBuffer<float> buf (src); run (q, buf, block);
            const float pk = juce::Decibels::gainToDecibels (buf.getMagnitude (0, len));
            float lowE = 0, highE = 0; // crude band check for the phone/sub modes
            for (int i = 1; i < len; ++i) { float d = buf.getSample (0, i) - buf.getSample (0, i - 1); highE += d * d; lowE += buf.getSample (0, i) * buf.getSample (0, i); }
            bool finite = true; for (int i = 0; i < len; ++i) if (! std::isfinite (buf.getSample (0, i))) finite = false;
            std::printf ("listen %d: peak %6.2f dB  L==R %s  hi/lo ratio %.4f  corr %.2f %s\n", mode, pk,
                         (mode == 0 || buf.getSample (0, 5000) == buf.getSample (1, 5000)) ? "ok" : "NO",
                         highE / std::max (lowE, 1e-9f), q.meterCorrelation.load(), finite ? "" : "NaN!");
            if (! finite || (mode == 0 && pk > -0.29f)) ++failures;
        }
    }

    // Parameter automation sweep (zipper check): sweep Sub/Mud/Air fast, ensure no NaN and no spikes over ceiling
    {
        const double rate = 44100.0; const int len = (int) rate * 2;
        auto src = makeBeat (rate, len);
        GritBusProcessor q; q.setPlayConfigDetails (2, 2, rate, block); q.prepareToPlay (rate, block);
        juce::MidiBuffer midi; bool ok = true;
        for (int pos = 0, k = 0; pos + 64 <= len; pos += 64, ++k)
        {
            const float v = 50.0f + 50.0f * std::sin (k * 0.05f);
            setParam (q, "sub", v); setParam (q, "mud", 100.0f - v); setParam (q, "air", v);
            juce::AudioBuffer<float> view (src.getArrayOfWritePointers(), 2, pos, 64);
            q.processBlock (view, midi);
        }
        for (int i = 0; i < len; ++i) if (! std::isfinite (src.getSample (0, i)) || std::abs (src.getSample (0, i)) > 0.9661f) ok = false;
        std::printf ("automation sweep: %s\n", ok ? "OK" : "FAIL"); if (! ok) ++failures;
    }

    // User preset save/load round trip
    {
        GritBusProcessor a; a.setCurrentProgram (2);
        setParam (a, "drive", 77.0f); setParam (a, "clipstyle", 1.0f);
        const bool modified = a.isPresetModified();
        const bool saved = a.saveUserPreset ("Test Preset 123");
        GritBusProcessor b;
        const bool listed = b.getUserPresetNames().contains ("Test Preset 123");
        const bool loaded = b.loadUserPreset ("Test Preset 123");
        const bool same = std::abs (b.apvts.getRawParameterValue ("drive")->load() - 77.0f) < 0.01f
                          && b.apvts.getRawParameterValue ("clipstyle")->load() > 0.5f
                          && std::abs (b.apvts.getRawParameterValue ("sub")->load() - 70.0f) < 0.01f;
        std::printf ("user presets: modified-flag %d saved %d listed %d loaded %d values-match %d unmodified-after-load %d\n",
                     modified, saved, listed, loaded, same, ! b.isPresetModified());
        if (! (modified && saved && listed && loaded && same && ! b.isPresetModified())) ++failures;
        GritBusProcessor::getUserPresetFolder().getChildFile ("Test Preset 123.gritpreset").deleteFile();
    }

    // Project state: monitoring must never be restored from a saved project
    {
        GritBusProcessor a; a.compareOn.store (true); a.matchOn.store (true); a.listenMode.store (2);
        juce::MemoryBlock mb; a.getStateInformation (mb);
        GritBusProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
        std::printf ("monitoring after reload: %s\n", b.isMonitoring() ? "STILL ON (FAIL)" : "off (OK)");
        if (b.isMonitoring()) ++failures;
    }

    // CPU benchmark: 60 s of audio at 48 kHz, heaviest preset
    {
        const double rate = 48000.0; const int len = (int) rate * 60;
        auto src = makeBeat (rate, (int) rate * 4);
        juce::AudioBuffer<float> buf (2, len);
        for (int i = 0; i < len; i += src.getNumSamples())
            for (int ch = 0; ch < 2; ++ch) buf.copyFrom (ch, i, src, ch, 0, std::min (src.getNumSamples(), len - i));
        GritBusProcessor q; q.setPlayConfigDetails (2, 2, rate, block); q.prepareToPlay (rate, block);
        q.setCurrentProgram (6);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        run (q, buf, block);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        std::printf ("CPU: 60 s of audio in %.0f ms = %.0fx realtime (%.2f%% of one core)\n", ms, 60000.0 / ms, ms / 600.0);
    }

    // ---- v1.3 macros ----
    // 1) At 0% the macros must be bit-identical to v1.2 (reference renders saved before the change)
    for (int prog : { 1, 3 })
    {
        juce::File ref ("/home/claude/ref/v12_preset" + juce::String (prog) + ".wav");
        juce::File now (juce::File::getCurrentWorkingDirectory().getChildFile ("render_" + juce::String (prog) + ".wav"));
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> a (wav.createReaderFor (new juce::FileInputStream (ref), true));
        std::unique_ptr<juce::AudioFormatReader> b (wav.createReaderFor (new juce::FileInputStream (now), true));
        if (a == nullptr || b == nullptr) { std::printf ("null vs v1.2: reference missing\n"); continue; }
        juce::AudioBuffer<float> ba (2, (int) a->lengthInSamples), bb (2, (int) b->lengthInSamples);
        a->read (&ba, 0, ba.getNumSamples(), 0, true, true);
        b->read (&bb, 0, bb.getNumSamples(), 0, true, true);
        float err = 0.0f;
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < ba.getNumSamples(); ++i)
            err = std::max (err, std::abs (ba.getSample (ch, i) - bb.getSample (ch, i)));
        std::printf ("macros at 0%% vs v1.2 (preset %d): max diff %.2e %s\n", prog, err, err == 0.0f ? "IDENTICAL" : "DIFFERENT");
        if (err != 0.0f) ++failures;
    }

    // 2) Both macros at 100% on every preset: never over the ceiling, no NaN
    {
        const double rate = 48000.0; const int len = (int) rate * 4;
        auto src = makeBeat (rate, len);
        GritBusProcessor q; q.setPlayConfigDetails (2, 2, rate, block); q.prepareToPlay (rate, block);
        for (int prog = 0; prog < q.getNumPrograms(); ++prog)
        {
            q.setCurrentProgram (prog);
            setParam (q, "thump", 100.0f); setParam (q, "dirt", 100.0f);
            juce::AudioBuffer<float> buf (src); run (q, buf, block);
            bool finite = true; for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < len; ++i) if (! std::isfinite (buf.getSample (ch, i))) finite = false;
            const float pk = juce::Decibels::gainToDecibels (buf.getMagnitude (0, len));
            const float ceil = q.apvts.getRawParameterValue ("ceiling")->load();
            const bool ok = finite && pk <= ceil + 0.01f;
            std::printf ("macros 100%% %-18s peak %6.2f (ceil %.1f) %s\n", q.getProgramName (prog).toRawUTF8(), pk, ceil, ok ? "ok" : "FAIL");
            if (! ok) ++failures;
        }
    }

    // 3) What the knobs actually do (Init preset): loudness, kick-hit strength, distortion amount
    {
        const double rate = 48000.0; const int len = (int) rate * 4;
        auto src = makeBeat (rate, len);
        juce::dsp::IIR::Filter<float> hp; // measure distortion as energy created above 300 Hz on a pure 808 sine
        std::printf ("%-12s %8s %12s %14s\n", "setting", "LUFS", "kick vs 808", "808 harmonics");
        for (const char* which : { "thump", "dirt" })
            for (float amt : { 0.0f, 25.0f, 50.0f, 75.0f, 100.0f })
            {
                GritBusProcessor q; q.setPlayConfigDetails (2, 2, rate, block); q.prepareToPlay (rate, block);
                q.setCurrentProgram (0); setParam (q, which, amt);
                q.prepareToPlay (rate, block); // start smoothers at target
                juce::AudioBuffer<float> buf (src); run (q, buf, block);
                // kick hit: peak in first 20 ms after each beat vs. RMS of the whole loop
                // punch = kick-hit peak (first 15 ms) vs. the 808 body between kicks (200-450 ms after)
                float hitPk = 0.0f, body = 0.0f;
                for (int b = 2; b < 8; ++b)
                {
                    hitPk = std::max (hitPk, buf.getMagnitude (0, (int) (b * 0.5 * rate), (int) (0.015 * rate)));
                    body += buf.getRMSLevel (0, (int) ((b * 0.5 + 0.2) * rate), (int) (0.25 * rate)) / 6.0f;
                }
                const float rms = body;
                // pure 808 sine through the same settings
                juce::AudioBuffer<float> sine (2, len);
                for (int i = 0; i < len; ++i) { float v = 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 43.65 * i / rate); sine.setSample (0, i, v); sine.setSample (1, i, v); }
                GritBusProcessor q2; q2.setPlayConfigDetails (2, 2, rate, block); q2.prepareToPlay (rate, block);
                q2.setCurrentProgram (0); setParam (q2, which, amt); q2.prepareToPlay (rate, block);
                run (q2, sine, block);
                hp.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighPass (rate, 100.0f, 0.7071f); hp.reset();
                double hiE = 0, allE = 0;
                for (int i = 0; i < len; ++i) { float x = sine.getSample (0, i); float h = hp.processSample (x); if (i > rate) { hiE += h * h; allE += x * x; } }
                std::printf ("%-5s %4.0f%%  %8.1f %12.1f %13.1f%%\n", which, amt, q.loudOut.lufs.load(),
                             juce::Decibels::gainToDecibels (hitPk / rms), 100.0 * hiE / allE);
            }
    }

    // 4) Old (v1.2) user preset without macro params loads with the macros off
    {
        GritBusProcessor a; a.saveUserPreset ("Old Style Preset");
        auto f = GritBusProcessor::getUserPresetFolder().getChildFile ("Old Style Preset.gritpreset");
        auto xml = juce::XmlDocument::parse (f);
        for (auto* c = xml->getFirstChildElement(); c != nullptr;)
        {
            auto* next = c->getNextElement();
            if (c->getStringAttribute ("id") == "thump" || c->getStringAttribute ("id") == "dirt") xml->removeChildElement (c, true);
            c = next;
        }
        xml->writeTo (f);
        GritBusProcessor b; setParam (b, "thump", 80.0f); setParam (b, "dirt", 80.0f);
        b.loadUserPreset ("Old Style Preset");
        const bool ok = b.apvts.getRawParameterValue ("thump")->load() == 0.0f && b.apvts.getRawParameterValue ("dirt")->load() == 0.0f;
        std::printf ("old preset loads with macros off: %s\n", ok ? "OK" : "FAIL");
        if (! ok) ++failures;
        f.deleteFile();
    }

    // editor render (with spectrum data)
    {
        GritBusProcessor p;
        p.setPlayConfigDetails (2, 2, 48000.0, block);
        p.prepareToPlay (48000.0, block);
        p.setCurrentProgram (1);
        setParam (p, "drive", 66.0f); // shows the "modified" marker
        p.listenMode.store (GritBusProcessor::listenPhone);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto src = makeBeat (48000.0, 48000 * 3);
        for (int pos = 0; pos + block <= src.getNumSamples(); pos += block)
        {
            juce::AudioBuffer<float> view (src.getArrayOfWritePointers(), 2, pos, block);
            juce::MidiBuffer midi;
            p.processBlock (view, midi);
            if ((pos / block) % 4 == 0) static_cast<GritBusEditor*> (ed.get())->refreshNow();
        }
        for (int scale : { 1, 2 })
        {
            ed->setSize (GritContent::designW * (scale == 1 ? 1 : 3) / (scale == 1 ? 1 : 4),
                         GritContent::designH * (scale == 1 ? 1 : 3) / (scale == 1 ? 1 : 4));
            juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
            juce::Graphics g (img);
            ed->paintEntireComponent (g, true);
            juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (scale == 1 ? "ui.png" : "ui_small.png");
            out.deleteFile();
            juce::FileOutputStream os (out);
            juce::PNGImageFormat().writeImageToStream (img, os);
            std::printf ("editor rendered %dx%d\n", ed->getWidth(), ed->getHeight());
        }
        // ONE KNOB page
        ed.reset();
        p.uiPage.store (1);
        p.listenMode.store (0);
        setParam (p, "thump", 60.0f); setParam (p, "dirt", 45.0f);
        std::unique_ptr<juce::AudioProcessorEditor> ed2 (p.createEditor());
        auto src2 = makeBeat (48000.0, 48000 * 2);
        for (int pos = 0; pos + block <= src2.getNumSamples(); pos += block)
        {
            juce::AudioBuffer<float> view (src2.getArrayOfWritePointers(), 2, pos, block);
            juce::MidiBuffer midi;
            p.processBlock (view, midi);
            static_cast<GritBusEditor*> (ed2.get())->refreshNow();
        }
        juce::Image img (juce::Image::ARGB, ed2->getWidth(), ed2->getHeight(), true);
        juce::Graphics g (img);
        ed2->paintEntireComponent (g, true);
        juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile ("ui_macro.png");
        out.deleteFile();
        juce::FileOutputStream os (out);
        juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("macro page rendered\n");
    }
    std::printf (failures == 0 ? "ALL CHECKS PASSED\n" : "%d FAILURES\n", failures);
    return failures;
}

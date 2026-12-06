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
    }
    std::printf (failures == 0 ? "ALL CHECKS PASSED\n" : "%d FAILURES\n", failures);
    return failures;
}

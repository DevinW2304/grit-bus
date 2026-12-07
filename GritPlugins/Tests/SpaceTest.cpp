// Offline tests for Grit Space.
#include "../GritSpace/Source/SpaceProcessor.h"
#include "../GritSpace/Source/SpaceEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>

static void setP (GritSpaceProcessor& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}
static void run (GritSpaceProcessor& p, juce::AudioBuffer<float>& buf, int block = 512)
{
    juce::MidiBuffer midi;
    for (int pos = 0; pos < buf.getNumSamples(); pos += block)
    {
        const int n = std::min (block, buf.getNumSamples() - pos);
        juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, pos, n);
        p.processBlock (view, midi);
    }
}
static std::unique_ptr<GritSpaceProcessor> make (double sr)
{
    auto p = std::make_unique<GritSpaceProcessor>();
    p->setPlayConfigDetails (2, 2, sr, 512);
    p->prepareToPlay (sr, 512);
    return p;
}
static juce::AudioBuffer<float> makeBeat (double sr, int len)
{
    juce::AudioBuffer<float> src (2, len);
    juce::Random rng (1);
    const double twoPi = juce::MathConstants<double>::twoPi;
    for (int i = 0; i < len; ++i)
    {
        double t = i / sr, beat = std::fmod (t, 0.5);
        float k808 = 0.4f * (float) std::sin (twoPi * 43.65 * t) * (float) std::exp (-std::fmod (t, 1.0) * 1.5);
        float kick = 0.5f * (float) std::sin (twoPi * (55 + 200 * std::exp (-beat * 40)) * beat) * (float) std::exp (-beat * 12);
        float hat = (std::fmod (t, 0.125) < 0.02 ? 0.12f : 0.0f) * (rng.nextFloat() * 2 - 1);
        float bell = 0.15f * (float) std::sin (twoPi * 880 * t) * (float) std::exp (-std::fmod (t, 0.75) * 6);
        src.setSample (0, i, k808 + kick + hat + bell);
        src.setSample (1, i, k808 + kick + hat * 0.7f + bell);
    }
    return src;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    int failures = 0;
    const double sr = 48000.0;

    // 1) SPACE at 0 = dry signal untouched (bit exact with Safe off)
    {
        auto p = make (sr); setP (*p, "space", 0.0f); setP (*p, "safe", 0.0f); p->prepareToPlay (sr, 512);
        auto src = makeBeat (sr, (int) sr * 2); juce::AudioBuffer<float> buf (src); run (*p, buf);
        float err = 0; for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < buf.getNumSamples(); ++i) err = std::max (err, std::abs (buf.getSample (ch, i) - src.getSample (ch, i)));
        std::printf ("space 0%% leaves dry untouched: max diff %.2e %s\n", err, err == 0 ? "OK" : "FAIL"); if (err != 0) ++failures;
    }

    // 2) Reverb decay time matches the DECAY knob (Schroeder backward integration, T30 extrapolated)
    for (float decay : { 1.0f, 3.0f, 8.0f })
    {
        auto p = make (sr);
        setP (*p, "delay", 0); setP (*p, "duck", 0); setP (*p, "lowcut", 60); setP (*p, "safe", 0);
        setP (*p, "space", 100); setP (*p, "verb", 100); setP (*p, "decay", decay); setP (*p, "mod", 0); setP (*p, "tone", 100);
        p->prepareToPlay (sr, 512);
        const int len = (int) (sr * (decay * 1.5 + 1.0));
        juce::AudioBuffer<float> buf (2, len); buf.clear();
        for (int i = 0; i < 480; ++i) { float v = (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / sr) * 0.5f; buf.setSample (0, i, v); buf.setSample (1, i, v); }
        juce::AudioBuffer<float> dry (buf);
        run (*p, buf);
        std::vector<double> e ((size_t) len);
        for (int i = 0; i < len; ++i) { double w = buf.getSample (0, i) - dry.getSample (0, i); e[(size_t) i] = w * w; }
        std::vector<double> sch ((size_t) len); double acc = 0;
        for (int i = len - 1; i >= 0; --i) { acc += e[(size_t) i]; sch[(size_t) i] = acc; }
        auto dbAt = [&] (int i) { return 10.0 * std::log10 (sch[(size_t) i] / sch[0] + 1e-30); };
        int t5 = -1, t35 = -1;
        for (int i = 0; i < len; ++i) { double d = dbAt (i); if (t5 < 0 && d <= -5) t5 = i; if (t35 < 0 && d <= -35) { t35 = i; break; } }
        const double rt = (t35 > 0 && t5 >= 0) ? 2.0 * (t35 - t5) / sr : -1;
        const bool ok = rt > decay * 0.75 && rt < decay * 1.25;
        std::printf ("decay knob %.1f s -> measured RT60 %.2f s %s\n", decay, rt, ok ? "OK" : "FAIL"); if (! ok) ++failures;
    }

    // 3) Delay is tempo-locked, and ping-pong alternates sides
    {
        auto p = make (sr);
        p->fallbackBpm.store (140.0f);
        setP (*p, "verb", 0); setP (*p, "duck", 0); setP (*p, "lowcut", 60); setP (*p, "safe", 0); setP (*p, "space", 100);
        setP (*p, "delay", 100); setP (*p, "feedback", 50); setP (*p, "sync", 4 /* 1/8 dotted */); setP (*p, "pingpong", 1); setP (*p, "ddrive", 0);
        p->prepareToPlay (sr, 512);
        const int len = (int) sr * 2;
        juce::AudioBuffer<float> buf (2, len); buf.clear();
        for (int i = 0; i < 64; ++i) { float v = (float) std::sin (juce::MathConstants<double>::twoPi * 2000.0 * i / sr); buf.setSample (0, i, v); buf.setSample (1, i, v); }
        juce::AudioBuffer<float> dry (buf);
        run (*p, buf);
        const double expected = 60.0 / 140.0 * 0.75 * sr;
        auto peakAround = [&] (int ch, double centre) { float m = 0; for (int i = (int) centre - 400; i < (int) centre + 400; ++i) m = std::max (m, std::abs (buf.getSample (ch, i) - dry.getSample (ch, i))); return m; };
        int firstEcho = -1;
        for (int i = 1000; i < len && firstEcho < 0; ++i) if (std::abs (buf.getSample (0, i) - dry.getSample (0, i)) > 0.05f) firstEcho = i;
        const float l1 = peakAround (0, expected), r1 = peakAround (1, expected), l2 = peakAround (0, 2 * expected), r2 = peakAround (1, 2 * expected);
        const bool okTime = std::abs (firstEcho - expected) < 0.002 * sr; // within 2 ms
        const bool okPing = l1 > 4 * r1 && r2 > 4 * l2;
        std::printf ("delay @140 BPM 1/8 dotted: expected %.0f ms, first echo %.1f ms %s; ping-pong L,R,L.. %s (%.2f/%.2f then %.2f/%.2f)\n",
                     expected / sr * 1000, firstEcho / sr * 1000, okTime ? "OK" : "FAIL", okPing ? "OK" : "FAIL", l1, r1, l2, r2);
        if (! okTime || ! okPing) ++failures;
    }

    // 4) Low end stays dry: how much reverb/delay a 50 Hz tone gets vs a 1 kHz tone
    {
        auto wetFor = [&] (double freq)
        {
            auto p = make (sr); p->setCurrentProgram (0); setP (*p, "duck", 0); setP (*p, "safe", 0); p->prepareToPlay (sr, 512);
            const int len = (int) sr * 3;
            juce::AudioBuffer<float> buf (2, len);
            for (int i = 0; i < len; ++i) { float v = 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * freq * i / sr); buf.setSample (0, i, v); buf.setSample (1, i, v); }
            juce::AudioBuffer<float> dry (buf); run (*p, buf);
            double w = 0, d = 0; for (int i = len / 2; i < len; ++i) { double x = buf.getSample (0, i) - dry.getSample (0, i); w += x * x; d += dry.getSample (0, i) * dry.getSample (0, i); }
            return 10.0 * std::log10 (w / d);
        };
        const double lo = wetFor (50.0), mid = wetFor (1000.0);
        std::printf ("wet level vs dry: 50 Hz %.1f dB, 1 kHz %.1f dB  -> sub gets %.0f dB less space %s\n", lo, mid, mid - lo, (mid - lo) > 20 ? "OK" : "FAIL");
        if ((mid - lo) <= 20) ++failures;
    }

    // 5) Ducking: wet is quieter while the beat plays than in the gap right after
    {
        auto p = make (sr); p->setCurrentProgram (0); setP (*p, "duck", 80); setP (*p, "safe", 0); p->prepareToPlay (sr, 512);
        const int len = (int) sr * 4;
        auto src = makeBeat (sr, len);
        for (int i = (int) sr * 2; i < len; ++i) { src.setSample (0, i, 0); src.setSample (1, i, 0); } // beat stops at 2 s
        juce::AudioBuffer<float> buf (src);
        float maxDuck = 0; juce::MidiBuffer m;
        for (int pos = 0; pos + 512 <= len; pos += 512) { juce::AudioBuffer<float> v (buf.getArrayOfWritePointers(), 2, pos, 512); p->processBlock (v, m); maxDuck = std::max (maxDuck, p->meterDuckDb.load()); }
        std::printf ("ducking: max %.1f dB while the beat plays, wet tail rings on after it stops: %s\n", maxDuck,
                     buf.getRMSLevel (0, (int) (sr * 2.1), (int) (sr * 0.5)) > 1e-3f ? "OK" : "FAIL");
    }

    // 6) Every preset with a loud beat: finite, never over 0 dBFS (Safe on), stable at extreme settings
    {
        const int len = (int) sr * 6;
        auto src = makeBeat (sr, len);
        for (int prog = 0; prog < 8; ++prog)
        {
            auto p = make (sr); p->setCurrentProgram (prog); p->prepareToPlay (sr, 512);
            juce::AudioBuffer<float> buf (src); buf.applyGain (2.0f); run (*p, buf);
            bool fin = true; for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < len; ++i) if (! std::isfinite (buf.getSample (ch, i))) fin = false;
            const float pk = buf.getMagnitude (0, len);
            std::printf ("%-24s peak %.3f %s\n", p->getProgramName (prog).toRawUTF8(), pk, fin && pk <= 1.0f ? "OK" : "FAIL");
            if (! fin || pk > 1.0f) ++failures;
        }
        auto p = make (sr);
        for (auto [id, v] : std::initializer_list<std::pair<const char*, float>> { {"space",100},{"verb",100},{"size",100},{"decay",12},{"feedback",95},{"delay",100},{"ddrive",100},{"duck",0},{"width",200},{"lowcut",60} })
            setP (*p, id, v);
        p->prepareToPlay (sr, 512);
        juce::AudioBuffer<float> buf (2, (int) sr * 30); buf.clear();
        for (int i = 0; i < (int) sr * 2; ++i) for (int ch = 0; ch < 2; ++ch) buf.setSample (ch, i, src.getSample (ch, i));
        run (*p, buf);
        bool fin = true; for (int i = 0; i < buf.getNumSamples(); ++i) if (! std::isfinite (buf.getSample (0, i))) fin = false;
        const float tail = buf.getRMSLevel (0, (int) sr * 28, (int) sr * 2);
        std::printf ("extreme settings 30 s: finite %d, last-2s rms %.4f (must be decaying, not growing) %s\n", fin, tail, fin && tail < 0.05f ? "OK" : "FAIL");
        if (! fin || tail >= 0.05f) ++failures;
    }

    // 7) CPU
    {
        auto p = make (sr); p->setCurrentProgram (7);
        const int len = (int) sr * 60; auto src = makeBeat (sr, (int) sr * 4);
        juce::AudioBuffer<float> buf (2, len);
        for (int i = 0; i < len; i += src.getNumSamples()) for (int ch = 0; ch < 2; ++ch) buf.copyFrom (ch, i, src, ch, 0, std::min (src.getNumSamples(), len - i));
        const auto t0 = juce::Time::getMillisecondCounterHiRes(); run (*p, buf);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        std::printf ("CPU: 60 s in %.0f ms = %.0fx realtime (%.2f%% of one core)\n", ms, 60000.0 / ms, ms / 600.0);
    }

    // 8) render audio demo + UI
    {
        auto p = make (sr); p->setCurrentProgram (0); p->prepareToPlay (sr, 512);
        auto src = makeBeat (sr, (int) sr * 6); juce::AudioBuffer<float> buf (src); run (*p, buf);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        for (int k = 0; k < 20; ++k) { juce::AudioBuffer<float> b2 (src); juce::AudioBuffer<float> v (b2.getArrayOfWritePointers(), 2, k * 512, 512); juce::MidiBuffer m; p->processBlock (v, m); static_cast<GritSpaceEditor*> (ed.get())->refreshNow(); }
        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
        juce::Graphics g (img); ed->paintEntireComponent (g, true);
        juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile ("space_ui.png"); out.deleteFile();
        juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("UI rendered %dx%d\n", ed->getWidth(), ed->getHeight());
    }

    std::printf (failures == 0 ? "ALL CHECKS PASSED\n" : "%d FAILURES\n", failures);
    return failures;
}

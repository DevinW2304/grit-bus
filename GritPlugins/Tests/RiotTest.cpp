// Offline tests for Grit Riot.
#include "../GritRiot/Source/RiotProcessor.h"
#include "../GritRiot/Source/RiotEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>

using P = GritRiotProcessor; using Buf = juce::AudioBuffer<float>;
static int failures = 0;
static void check (bool ok, const juce::String& msg) { std::printf ("%-5s %s\n", ok ? "OK" : "FAIL", msg.toRawUTF8()); if (! ok) ++failures; }

struct Host : juce::AudioPlayHead
{
    double bpm = 120, ppq = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (bpm); i.setPpqPosition (ppq); i.setIsPlaying (playing); return i; }
};
static Host host;
static void setP (P& p, const juce::String& id, float v) { auto* q = p.apvts.getParameter (id); jassert (q); q->setValueNotifyingHost (q->convertTo0to1 (v)); }
static std::unique_ptr<P> make (double sr, int preset = -1)
{
    auto p = std::make_unique<P>(); p->loadPreset (preset < 0 ? P::numPresets() - 1 : preset);
    if (preset < 0) { setP (*p, "safe", 0); setP (*p, "lowsafe", 0); }
    p->setPlayHead (&host); p->setPlayConfigDetails (2, 2, sr, 4096); p->prepareToPlay (sr, 4096); host.ppq = 0; host.bpm = 120; host.playing = true; return p;
}
static void run (P& p, Buf& b, double sr, int block = 512)
{
    juce::MidiBuffer m;
    for (int pos = 0; pos < b.getNumSamples(); pos += block)
    {
        const int n = std::min (block, b.getNumSamples() - pos);
        Buf v (b.getArrayOfWritePointers(), 2, pos, n); p.processBlock (v, m); host.ppq += n * host.bpm / 60.0 / sr;
    }
}
static Buf sine (double sr, int len, double hz, float amp = 0.4f)
{
    Buf b (2, len); for (int i = 0; i < len; ++i) { float v = amp * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / sr); b.setSample (0, i, v); b.setSample (1, i, v); } return b;
}
static Buf noise (int len) { Buf b (2, len); juce::Random r (3); for (int c = 0; c < 2; ++c) for (int i = 0; i < len; ++i) b.setSample (c, i, r.nextFloat() - 0.5f); return b; }
static float maxDiff (const Buf& a, const Buf& b) { float m = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) m = std::max (m, std::abs (a.getSample (c, i) - b.getSample (c, i))); return m; }
static bool finite (const Buf& b) { for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false; return true; }
static double toneDb (const Buf& b, int from, int n, double hz, double sr)
{
    double re = 0, im = 0; for (int i = 0; i < n; ++i) { double w = 0.5 - 0.5 * std::cos (6.283185307 * i / n), ph = 6.283185307 * hz * i / sr, v = b.getSample (0, from + i) * w; re += v * std::cos (ph); im += v * std::sin (ph); }
    return 20 * std::log10 (4 * std::sqrt (re * re + im * im) / n + 1e-12);
}
static Buf beat (double sr, int len, double bpm) // dark minor loop: bells, pad, drums, 808
{
    Buf b (2, len); juce::Random r (5); const double tp = 6.283185307179586, q = 60.0 / bpm;
    const int mel[16] = { 69, -1, 72, 76, -1, 74, 72, -1, 68, -1, 71, 76, -1, 74, 71, -1 }; const int bass[8] = { 33, 33, 0, 33, 32, 32, 0, 28 };
    double lp = 0;
    for (int i = 0; i < len; ++i)
    {
        const double t = i / sr, s16 = t / (q / 4); const int k = (int) s16; const double ts = (s16 - k) * q / 4;
        double L = 0, R = 0;
        for (int back = 0; back < 6; ++back) { const int kk = k - back; if (kk < 0) break; const int nn = mel[kk % 16]; if (nn < 0) continue; const double tt = ts + back * q / 4, f = 440 * std::pow (2, (nn - 69) / 12.0);
            const double e = std::exp (-tt * 4.5), v = 0.15 * e * (std::sin (tp * f * tt + 1.6 * std::exp (-tt * 9) * std::sin (tp * f * 3.01 * tt))); L += v * (kk % 2 ? 1 : .6); R += v * (kk % 2 ? .6 : 1); }
        const int bar = (k / 16) % 2; const double roots[2][3] = { { 220, 261.63, 329.63 }, { 207.65, 246.94, 329.63 } };
        for (double f : roots[bar]) { L += 0.018 * (2 * std::fmod (t * f, 1.0) - 1); R += 0.018 * (2 * std::fmod (t * f * 1.004, 1.0) - 1); }
        const int e8 = (k / 2) % 8; int st = e8; while (st > 0 && bass[st] == 0) --st; const double t8 = ts + (k % 2) * q / 4 + (e8 - st) * q / 2, bf = 440 * std::pow (2, (bass[st] - 69) / 12.0);
        double sub = std::tanh (1.7 * std::sin (tp * bf * t8)) * 0.30 * std::exp (-t8 * 1.4) * std::min (1.0, t8 * 300);
        const int kick[16] = { 1,0,0,0,0,0,1,0,0,0,1,0,0,0,0,0 }; int kb = 0; while (kb < 4 && ! kick[(k - kb + 160) % 16]) ++kb; const double tk = ts + kb * q / 4;
        if (kb < 4) sub += 0.45 * std::sin (tp * (48 * tk + 5.5 * (1 - std::exp (-tk * 45)))) * std::exp (-tk * 11);
        const double w = r.nextDouble() * 2 - 1; lp += 0.35 * (w - lp); const double hat = (w - lp) * 0.10 * std::exp (-ts * (k % 4 == 2 ? 25 : 70));
        const int sn = (k + 8) % 16; double sd = 0; if (sn < 3) { const double tt = ts + sn * q / 4; sd = 0.30 * (lp * 1.2 + 0.4 * std::sin (tp * 190 * tt)) * std::exp (-tt * 17); }
        b.setSample (0, i, (float) (L + sub + hat * .8 + sd)); b.setSample (1, i, (float) (R + sub + hat + sd));
    }
    return b;
}
static void wav (const Buf& b, double sr, const char* name)
{
    auto f = juce::File::getCurrentWorkingDirectory().getChildFile (name); f.deleteFile();
    std::unique_ptr<juce::AudioFormatWriter> w (juce::WavAudioFormat().createWriterFor (new juce::FileOutputStream (f), sr, 2, 16, {}, 0)); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 48000; const int step = 6000; // 1/16 at 120 BPM
    { auto p = make (sr); auto s = noise (96000); Buf b (s); run (*p, b, sr); check (maxDiff (s, b) == 0, "empty pattern passes audio through bit-exact"); }
    { auto p = make (sr); setP (*p, "lowsafe", 120); double worst = 0; for (double f : { 40., 80., 120., 200., 1000., 8000. }) { auto s = sine (sr, 48000, f); Buf b (s); p->prepareToPlay (sr, 512); run (*p, b, sr); worst = std::max (worst, std::abs (toneDb (b, 24000, 24000, f, sr) - toneDb (s, 24000, 24000, f, sr))); }
      check (worst < 0.1, "Low Safe split is flat when idle: worst " + juce::String (worst, 3) + " dB"); }
    { auto p = make (sr); p->setStep (0, P::stutter, 4, 1); setP (*p, "stutter_1", 4); auto s = noise (96000); Buf b (s); run (*p, b, sr);
      float e = 0; for (int k = 1; k < 4; ++k) for (int i = 700; i < 1500; ++i) e = std::max (e, std::abs (b.getSample (0, 4 * step + k * 1500 + i) - s.getSample (0, 4 * step + i)));
      float o = 0; for (int i = 0; i < 4 * step; ++i) o = std::max (o, std::abs (b.getSample (0, i) - s.getSample (0, i))); for (int i = 5 * step + 1500; i < 90000; ++i) o = std::max (o, std::abs (b.getSample (0, i) - s.getSample (0, i)));
      check (e < 1e-3f && o < 1e-5f, "stutter repeats the slice 4x on step 5 only (err " + juce::String (e, 6) + " / " + juce::String (o, 7) + ")"); }
    { auto p = make (sr); p->setStep (0, P::reverse, 4, 1); p->setStep (0, P::reverse, 5, 1); auto s = noise (96000); Buf b (s); run (*p, b, sr);
      float e = 0; for (int i = 1; i < 11990; ++i) e = std::max (e, std::abs (b.getSample (0, 4 * step + i) - s.getSample (0, 4 * step - i))); check (e < 1e-3f, "reverse plays the last two steps backwards (err " + juce::String (e, 6) + ")"); }
    { auto p = make (sr); for (int i = 8; i < 12; ++i) p->setStep (0, P::tape, i, 1); auto s = sine (sr, 96000, 440); Buf b (s); run (*p, b, sr);
      const float a0 = b.getRMSLevel (0, 8 * step, step), a1 = b.getRMSLevel (0, 12 * step - 600, 500), a2 = b.getRMSLevel (0, 13 * step, step); check (a0 > 0.2f && a1 < 0.02f && a2 > 0.27f, "tape stop halts by the end of its run and comes back: " + juce::String (a0, 3) + " > " + juce::String (a1, 4) + " > " + juce::String (a2, 3)); }
    for (int semi : { -12, 7, 12 }) { auto p = make (sr); for (int i = 0; i < 16; ++i) p->setStep (0, P::pitch, i, 1); setP (*p, "pitch_1", (float) semi); auto s = sine (sr, 96000, 440); Buf b (s); run (*p, b, sr);
      double best = -200, bf = 0; for (double f = 150; f < 1000; f += 2) { double d = toneDb (b, 30000, 48000, f, sr); if (d > best) { best = d; bf = f; } } const double want = 440 * std::pow (2, semi / 12.0); check (std::abs (bf - want) < want * 0.03, "pitch " + juce::String (semi) + ": strongest tone " + juce::String (bf) + " Hz, target " + juce::String (want, 1)); }
    { auto p = make (sr); for (int i = 0; i < 16; ++i) p->setStep (0, P::gate, i, 1); setP (*p, "gate_1", 2); setP (*p, "gate_2", 50); Buf b (2, 96000); for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill (b.getWritePointer (c), 0.5f, 96000); run (*p, b, sr);
      check (b.getSample (0, step + 1000) > 0.49f && b.getSample (0, step + 2900) < 0.01f && b.getSample (0, step + 4400) > 0.49f && b.getSample (0, step + 5900) < 0.01f, "gate opens and closes on the grid"); }
    { auto p = make (sr); p->setStep (0, P::gate, 1, 1); setP (*p, "gate_1", 1); setP (*p, "gate_2", 5); setP (*p, "swing", 100); Buf b (2, 24000); for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill (b.getWritePointer (c), 0.5f, 24000); run (*p, b, sr); int first = -1; for (int i = 0; i < 24000 && first < 0; ++i) if (b.getSample (0, i) < 0.25f) first = i; check (std::abs (first - (9000 + 150)) < 60, "full swing moves step 2 half a step late (sample " + juce::String (first) + ")"); }
    { auto lows = [&] (float ls) { auto p = make (sr); setP (*p, "lowsafe", ls); for (int i = 0; i < 16; ++i) { p->setStep (0, P::wreck, i, 1); p->setStep (0, P::gate, i, 1); } auto s = sine (sr, 96000, 45); Buf b (s); run (*p, b, sr); double h = 0; for (int k = 2; k < 20; ++k) h += std::pow (10, toneDb (b, 48000, 48000, 45.0 * k, sr) / 10); return std::make_pair (toneDb (b, 48000, 48000, 45, sr) - toneDb (s, 48000, 48000, 45, sr), 10 * std::log10 (h) - toneDb (b, 48000, 48000, 45, sr)); };
      auto on = lows (150), off = lows (0); check (std::abs (on.first) < 0.6 && on.second < off.second - 15, "Low Safe keeps a 45 Hz sub: level " + juce::String (on.first, 2) + " dB, distortion " + juce::String (on.second, 1) + " dB (vs " + juce::String (off.second, 1) + " dB with it off)"); }
    { auto p = make (sr); for (int i = 0; i < 16; ++i) p->setStep (0, P::wreck, i, 1); setP (*p, "wreck_1", 40); double worst = -99, least = 99; for (float amp : { 0.05f, 0.2f, 0.6f }) { auto s = beat (sr, 192000, 120); s.applyGain (amp); Buf b (s); p->prepareToPlay (sr, 512); run (*p, b, sr); double d = 20 * std::log10 (b.getRMSLevel (0, 0, 192000) / s.getRMSLevel (0, 0, 192000)); worst = std::max (worst, d); least = std::min (least, d); } check (worst < 4 && least > -4, "max Wreck stays near the original loudness: " + juce::String (least, 1) + " to " + juce::String (worst, 1) + " dB"); }
    { // clicks: a smooth tone through the jumpy lanes must not jump by more than a small fraction of full scale
      for (int l : { 0, 1, 2, 3, 4, 7, 8, 9 }) { auto p = make (sr); for (int i = 0; i < 16; i += 3) p->setStep (0, l, i, 1); auto s = sine (sr, 192000, 110, 0.5f); Buf b (s); run (*p, b, sr); float m = 0; for (int i = 1; i < 192000; ++i) m = std::max (m, std::abs (b.getSample (0, i) - b.getSample (0, i - 1))); check (m < 0.06f, juce::String ("no hard clicks in ") + P::lane (l).name + ": biggest sample-to-sample jump " + juce::String (m, 4)); } }
    { auto s = beat (sr, 192000, 140); Buf ref; float worst = 0; for (int bs : { 512, 1, 64, 333, 4096 }) { auto p = make (sr, 5); host.bpm = 140; Buf b (s); run (*p, b, sr, bs); if (bs == 512) ref = b; else worst = std::max (worst, maxDiff (ref, b)); } check (worst < 0.02f, "same result at any FL Studio buffer size (max diff " + juce::String (worst, 5) + ")"); }
    { bool ok = true; float pk = 0; for (double r : { 44100., 48000., 96000. }) for (int k = 0; k < P::numPresets(); ++k) for (int pat = 0; pat < 2; ++pat) { auto p = make (r, k); setP (*p, "safe", 1); setP (*p, "chain", 0); setP (*p, "pattern", (float) pat); host.bpm = 140; auto b = beat (r, (int) r * 4, 140); b.applyGain (2); run (*p, b, r); ok = ok && finite (b); pk = std::max (pk, b.getMagnitude (0, b.getNumSamples())); } check (ok && pk <= 1.0f, "every preset at 44.1/48/96k: finite, peak " + juce::String (pk, 4)); }
    { bool ok = true, filled = true; float pk = 0; auto s = beat (sr, 96000, 140); juce::Random r (9); auto p = make (sr, 0); int cells = 0;
      for (int k = 0; k < 300; ++k) { p->random.setSeed (k); setP (*p, "chaos", (float) r.nextInt (101)); setP (*p, "rate", (float) r.nextInt (6)); setP (*p, "length", (float) (1 + r.nextInt (16))); setP (*p, "swing", (float) r.nextInt (101)); setP (*p, "chain", (float) r.nextInt (4)); p->moveLane (r.nextInt (P::numLanes), r.nextInt (P::numLanes)); p->randomiseSteps(); p->randomiseKnobs(); host.bpm = 40 + r.nextInt (260); if (k % 3 == 0) host.ppq = r.nextDouble() * 64 - 8; if (k % 7 == 0) host.playing = ! host.playing;
        int c = 0; for (int l = 0; l < P::numLanes; ++l) for (int i = 0; i < 16; ++i) c += p->getStep (p->shownPattern(), l, i) > 0; cells += c; filled = filled && c > 0; Buf b (s); b.applyGain (2); run (*p, b, sr, 1 + r.nextInt (2048)); ok = ok && finite (b); pk = std::max (pk, b.getMagnitude (0, 96000)); }
      check (ok && filled && pk <= 1.0f, "300 random setups with tempo changes, jumps and stops: finite, never empty, peak " + juce::String (pk, 4) + ", avg " + juce::String (cells / 300) + " steps"); }
    { auto p = make (sr, 0); setP (*p, "chain", 0); setP (*p, "crush_lock", 1); p->setStep (0, P::crush, 5, 0.5f); float before[16]; for (int i = 0; i < 16; ++i) before[i] = p->getStep (0, P::crush, i); bool same = true; for (int k = 0; k < 20; ++k) p->randomiseSteps(); for (int i = 0; i < 16; ++i) same = same && before[i] == p->getStep (0, P::crush, i); check (same, "locked lane survives Random"); }
    { auto p = make (sr, 6); const float b0 = p->getStep (0, 1, 2), k0 = p->apvts.getRawParameterValue ("lowsafe")->load(); p->loadPreset (5); p->undo(); check (p->getStep (0, 1, 2) == b0 && p->apvts.getRawParameterValue ("lowsafe")->load() == k0, "Undo restores steps and knobs"); }
    { auto p = make (sr, 4); p->setStep (2, 5, 7, 0.43f); setP (*p, "pattern", 2); p->moveLane (0, 6); setP (*p, "chain", 0); juce::MemoryBlock mb; p->getStateInformation (mb); P q; q.setStateInformation (mb.getData(), (int) mb.getSize()); bool ok = q.shownPattern() == 2 && q.presetLabel == p->presetLabel && q.laneAt (6) == P::stutter; for (int a = 0; a < 4; ++a) for (int l = 0; l < P::numLanes; ++l) for (int i = 0; i < 16; ++i) ok = ok && std::abs (q.getStep (a, l, i) - p->getStep (a, l, i)) < 0.001f; q.setStateInformation ("junk", 4); check (ok, "patterns and settings save and reload with the project"); }
    { auto p = make (sr, 5); for (int l = 0; l < P::numLanes; ++l) for (int i = 0; i < 16; ++i) p->setStep (0, l, i, 1); auto b = beat (sr, (int) sr * 30, 140); const auto t0 = juce::Time::getMillisecondCounterHiRes(); run (*p, b, sr); const double pc = (juce::Time::getMillisecondCounterHiRes() - t0) / 300; check (pc < 10, "CPU with every step of every lane on: " + juce::String (pc, 2) + "% of one core"); }

    // ---- new in 1.1 ----
    { auto p = make (sr); for (int i = 0; i < 8; ++i) p->setStep (0, P::half, i, 1); setP (*p, "half_2", 8); auto s = noise (96000); Buf b (s); run (*p, b, sr); float e = 0; for (int i = 200; i < 23990; ++i) e = std::max (e, std::abs (b.getSample (0, 2 * i) - s.getSample (0, i))); check (e < 1e-3f, "half-time plays the first half of the loop at half speed (err " + juce::String (e, 6) + ")"); }
    { auto p = make (sr); p->setStep (0, P::echo, 0, 1); setP (*p, "echo_1", 1); setP (*p, "echo_2", 50); setP (*p, "echo_mix", 100); Buf b (2, 96000); b.clear(); for (int i = 0; i < 48; ++i) for (int c = 0; c < 2; ++c) b.setSample (c, 1000 + i, 0.5f * (float) std::sin (0.262 * i)); for (int i = 0; i < 48; ++i) for (int c = 0; c < 2; ++c) b.setSample (c, 15000 + i, 0.5f); run (*p, b, sr);
      int at = -1; for (int i = 2000; i < 96000 && at < 0; ++i) if (i < 14990 || i > 15060) if (std::abs (b.getSample (0, i)) > 0.05f) at = i; const float late = b.getMagnitude (0, 24900, 1000), wrong = b.getMagnitude (0, 26900, 1000); check (std::abs (at - 13000) < 70 && late < 0.35f && late > 0.02f && wrong < 0.02f, "echo lands an 1/8 later (sample " + juce::String (at) + ") and only repeats the lit step"); }
    { bool ok = true; const int want[4][4] = { { 2, 2, 2, 2 }, { 0, 1, 0, 1 }, { 0, 0, 0, 1 }, { 0, 1, 2, 3 } }; for (int c = 0; c < 4; ++c) for (int b = 0; b < 4; ++b) ok = ok && P::chainPattern (c, b, 2) == want[c][b] && P::chainPattern (c, b - 4, 2) == want[c][b];
      auto p = make (sr); setP (*p, "chain", 2); p->setStep (1, P::gate, 0, 1); setP (*p, "gate_1", 1); setP (*p, "gate_2", 5); setP (*p, "gate_3", 0); Buf b (2, 96000 * 4); for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill (b.getWritePointer (c), 0.5f, 96000 * 4); run (*p, b, sr); check (ok && b.getSample (0, 96000 + 3000) > 0.49f && b.getSample (0, 96000 * 2 + 3000) > 0.49f && b.getSample (0, 96000 * 3 + 3000) < 0.01f, "chain A A A B plays B on the fourth bar"); }
    { auto p = make (sr); for (int i = 0; i < 16; ++i) { p->setStep (0, P::wreck, i, 1); p->setStep (0, P::filter, i, 1); } setP (*p, "wreck_1", 30); setP (*p, "filter_1", -80); auto s = sine (sr, 48000, 1000); Buf a (s), b (s); run (*p, a, sr); p->moveLane (P::filter, P::wreck); p->prepareToPlay (sr, 512); host.ppq = 0; run (*p, b, sr); auto harm = [&] (const Buf& x) { return toneDb (x, 24000, 24000, 3000, sr); }; check (harm (b) > harm (a) + 10, "dragging Filter above Wreck changes the sound (3rd harmonic " + juce::String (harm (a), 1) + " to " + juce::String (harm (b), 1) + " dB)"); }
    { bool ok = true; juce::String worst; double w = 99; for (int semi : { -12, -5, 7, 12 }) for (double f : { 220.0, 523.25 }) { auto p = make (sr); for (int i = 0; i < 16; ++i) p->setStep (0, P::pitch, i, 1); setP (*p, "pitch_1", (float) semi); auto s = sine (sr, 96000, f); Buf b (s); run (*p, b, sr); const double t = f * std::pow (2, semi / 12.0); double tot = 0; for (int i = 48000; i < 96000; ++i) tot += b.getSample (0, i) * b.getSample (0, i); tot = 10 * std::log10 (2 * tot / 48000); double best = -99; for (double d = -3; d <= 3; d += 0.5) best = std::max (best, toneDb (b, 48000, 48000, t + d, sr)); const double purity = best - tot; if (-purity > -w || w == 99) { } if (purity < w) { w = purity; worst = juce::String (semi) + " st at " + juce::String (f, 0) + " Hz"; } } check (w > -1.0, "pitch shifting stays a clean note: worst case keeps " + juce::String (100 * std::pow (10, w / 10), 0) + "% of its energy on the right note (" + worst + ")"); juce::ignoreUnused (ok); }
    { auto p = make (sr, 5); p->pushUndo(); setP (*p, "wreck_1", 3); p->setStep (0, 0, 0, 1); p->undo(); const bool u = std::abs (p->param ("wreck_1") - 26) < 0.01f && p->getStep (0, 0, 0) == 0; p->redo(); check (u && std::abs (p->param ("wreck_1") - 3) < 0.01f && p->getStep (0, 0, 0) == 1, "undo and redo cover knobs and steps"); }
    { auto f = P::userPresetFolder().getChildFile ("zz riot test.riot"); auto p = make (sr, 7); p->moveLane (2, 0); const bool saved = p->saveUserPreset ("zz riot test"); P q; const bool loaded = q.loadUserPreset (f); check (saved && loaded && q.laneAt (0) == P::tape && std::abs (q.param ("stutter_1") - 8) < 0.01f && ! q.loadUserPreset (juce::File ("/nope")), "your own presets save and load"); f.deleteFile(); }

    { // mouse: click, height drag, paint, erase, reorder, lamp, undo
      auto p = make (sr); std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor()); RiotScreen* sc = nullptr;
      for (auto* c : static_cast<GritRiotEditor*> (ed.get())->getContent().getChildren()) if (auto* s = dynamic_cast<RiotScreen*> (c)) sc = s;
      auto ev = [&] (juce::Point<float> at, juce::Point<float> from, bool right = false) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, right ? juce::ModifierKeys::rightButtonModifier : juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, sc, sc, {}, from, {}, 1, at != from); };
      auto gesture = [&] (juce::Point<float> a, juce::Point<float> b, bool right = false) { sc->mouseDown (ev (a, a, right)); if (a != b) { sc->mouseDrag (ev (a + (b - a) * 0.5f, a, right)); sc->mouseDrag (ev (b, a, right)); } sc->mouseUp (ev (b, a, right)); };
      auto at = [&] (int row, int s) { return sc->cell (row, s).getCentre(); };
      gesture (at (5, 3), at (5, 3)); bool ok = p->getStep (0, 5, 3) == 1 && p->uiLane.load() == 5; gesture (at (5, 3), at (5, 3)); ok = ok && p->getStep (0, 5, 3) == 0; check (ok, "click switches a step on and off and selects the effect");
      gesture (at (6, 2), at (6, 2).translated (0, 30)); check (std::abs (p->getStep (0, 6, 2) - 0.5f) < 0.02f, "dragging down sets the height");
      gesture (at (1, 4), at (1, 9)); ok = true; for (int i = 0; i < 16; ++i) ok = ok && (p->getStep (0, 1, i) > 0) == (i >= 4 && i <= 9); gesture (at (1, 5), at (1, 7), true); check (ok && p->getStep (0, 1, 6) == 0 && p->getStep (0, 1, 8) > 0, "drag paints, right-drag erases");
      gesture ({ 80.0f, at (7, 0).y }, { 80.0f, at (2, 0).y }); check (p->laneAt (2) == P::filter && p->laneAt (3) == P::tape && p->laneAt (7) == P::wreck, "dragging a name reorders the chain"); p->undo(); check (p->laneAt (7) == P::filter, "undo puts it back");
      gesture (sc->tool (0, 0).getCentre().toFloat(), sc->tool (0, 0).getCentre().toFloat()); check (p->param ("stutter_on") < 0.5f, "lamp bypasses an effect"); }
    // demo: 4 bars dry, then 4 bars of each preset, exactly as the presets load (chains included)
    { const double bpm = 140; const int bar = (int) std::round (sr * 240 / bpm); const char* order[] = { "", "Hit the Corners", "Backwards Bells", "Half-Time Haze", "Octave Glitch", "Rage Chops", "Dub Throw", "Full Riot" }; const int n = (int) std::size (order);
      auto src = beat (sr, bar * 4 * n, bpm); auto p = make (sr); Buf out (src); host.bpm = bpm;
      for (int k = 0; k < n; ++k) { for (int i = 0; i < P::numPresets(); ++i) if (P::presetName (i) == order[k]) { p->loadPreset (i); setP (*p, "safe", 1); if (p->param ("lowsafe") < 30) setP (*p, "lowsafe", 120); } host.ppq = k * 16.0; Buf v (out.getArrayOfWritePointers(), 2, k * 4 * bar, bar * 4); run (*p, v, sr); } wav (out, sr, "riot_demo.wav"); }
    { auto shot = [&] (int preset, int lane, const char* name) { auto p = make (sr, preset); host.bpm = 140; auto b = beat (sr, 82286 + 48000, 140); p->uiLane.store (lane); std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor()); run (*p, b, sr); for (int i = 0; i < 3; ++i) static_cast<GritRiotEditor*> (ed.get())->refreshNow();
        juce::Image img (juce::Image::ARGB, ed->getWidth() * 3 / 2, ed->getHeight() * 3 / 2, true); juce::Graphics g (img); g.addTransform (juce::AffineTransform::scale (1.5f)); ed->paintEntireComponent (g, true);
        auto f = juce::File::getCurrentWorkingDirectory().getChildFile (name); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os); };
      shot (5, P::wreck, "riot_ui.png"); for (int l = 0; l < P::numLanes; ++l) shot (l == 3 ? 8 : 6, l, ("lane" + juce::String (l) + ".png").toRawUTF8()); }
    std::printf (failures ? "%d FAILURES\n" : "ALL CHECKS PASSED\n", failures); return failures;
}

# Grit Plugins: Grit Bus + Grit Space

This repo builds two plugins:
- **Grit Bus**: dark / distorted / bass-heavy mix-and-master chain (below).
- **Grit Space**: reverb + tempo-synced delay that makes beats sound fuller without muddying the low end (see the Grit Space section).

Recommended order on the FL Studio **Master**: **Grit Space** first, then **Grit Bus** last, so Grit Bus's clipper and ceiling catch everything.

---

# Grit Bus

A one-plugin mix/master chain for dark, distorted, bass-heavy type beats. Drop it on the **Master** (or a drum/808 bus) in FL Studio.

## What's new in v1.3
- New **ONE KNOB** page (tab at the top) with two big macros that work on top of everything on the MAIN page:
  - **THUMP**: kick/808 hits get pushed up and the space between them pulled down slightly, plus a bit more clipper drive. The kick cuts through without going over the ceiling.
  - **DIRT**: a dedicated distortion stage. The low end gets a rounded growl and everything above gets a bright, cutting bite, with the fizz filtered off. It ramps smoothly: blended in up to ~70%, then it keeps driving harder.
- At 0% both macros are completely switched off (tested bit-identical to v1.2), so old projects sound exactly the same.
- New preset **One Knob Start**. Presets saved with v1.2 load with the macros off.

## What's new in v1.2
- **Listen modes** (top bar): **Mono**, **Phone** (simulates a phone speaker with no real sub) and **Sub only**. This is the fastest way to check whether your 808 still comes through on a phone. They're for monitoring only.
- **Clip Style**: **Soft** (rounded) or **Hard** (brickwall, the slammed type-beat sound). New preset **Hard Clip Bounce**.
- **Save your own presets**: choose *Save current as...* in the preset menu. They're saved in `Documents/Grit Bus/Presets` and show under "Yours". A `*` after the preset name means you've changed something since loading it.
- **Phase meter** under the loudness readout. If the bar goes left of center (red), parts of the mix cancel out in mono, so lower **Width**.
- **A/B, Level Match and Listen are no longer saved with your project**, and an orange banner shows while any of them are on, so you can't accidentally export a muted or filtered beat.
- Automating Sub / Mud Cut / Air no longer makes zipper noise.
- Faster gain math. The whole chain uses about 3% of one CPU core.

## What's new in v1.1
- **808 Drive**: distorts only the low end (<150 Hz) so 808s grow harmonics you can hear on phones and laptop speakers, with the fizz filtered off.
- **Punch**: transient restore that brings back the kick/snare attack that distortion and clipping flatten.
- **Glue** now ignores the sub (90 Hz sidechain filter) so the 808 doesn't make the whole beat pump, and has a slightly slower attack to keep the kick's front edge.
- **Spectrum analyzer** (tilted so a balanced mix reads roughly flat; the 808/sub zone is shaded).
- **LUFS loudness meter** (3-second short-term) and peak readout.
- **A/B compare**: hear the untouched original, latency-aligned, with one click.
- **Level Match**: turns the processed sound down to the original's loudness so you judge tone, not volume. Turn it **off** before exporting.
- New preset **Phone Speaker 808**. Hover over any control for a tooltip, and drag the bottom-right corner to resize the window.
- The ceiling is now guaranteed even while switching presets.

## Signal flow
Input → rumble cut (25 Hz) → **Sub** → **Mud Cut** → **808 Drive** + **Drive** (Warm / Grit / Crush, 4x oversampled, parallel **Mix**) → **Punch** → **Glue** → **Air** → **Width** + **Mono Bass** (<120 Hz) → **Clip** (4x oversampled soft clipper) → **Ceiling** → **Output**

| Knob | What it does |
|---|---|
| Sub | Low shelf at 60 Hz, up to +9 dB. More 808 weight. |
| Mud Cut | Dip at 280 Hz, up to −6 dB. Clears the boxy zone so the 808 hits harder. |
| 808 Drive | Saturates only the low band (<150 Hz), up to +24 dB. |
| Drive | Pushes up to +30 dB into the full-mix saturator (level-compensated). |
| Mode | **Warm** = smooth tape-like, **Grit** = asymmetric (thick even harmonics), **Crush** = hard, aggressive. |
| Mix | Parallel blend of clean vs. driven signal. |
| Punch | Transient restore: up to ~9 dB on attacks. |
| Glue | One-knob bus compressor (threshold, ratio and makeup move together). Sidechain ignores sub. |
| Air | High shelf at 9 kHz, up to +6 dB. |
| Width | Stereo width of everything above 120 Hz (100% = unchanged). |
| Mono Bass | Keeps the low end centered (keep on for 808s). |
| Clip | Pushes up to +12 dB into the clipper. This is your loudness knob. |
| Clip Style | Soft = rounded clipping, Hard = brickwall. |
| Ceiling | Max output peak level. |

Double-click any knob to reset it. Presets are in the top-right menu.

---

# Grit Space

Reverb + delay built for beats: the space goes around your sounds, not under your 808.

| Control | What it does |
|---|---|
| **SPACE** (big knob) | Turns the whole reverb + delay up or down together. 0% = completely dry. |
| Reverb Level / Size / Decay | How much, how big, how long (0.3–12 s, measured to match the knob). |
| Pre-Delay | Gap before the reverb starts. Keeps the dry hit punchy. |
| Tone | Dark to bright reverb. |
| **Low Cut** | Nothing below this goes into the reverb or delay. Default 300 Hz keeps 808s and kicks dry and tight. |
| Mod | Slow movement in the tail: lush, not metallic. |
| Delay Level / Time | Echo amount, locked to your FL Studio tempo (1/2 to 1/16, dotted and triplet). |
| Feedback / Tone / Drive | How many repeats, how dark they get, and how dirty (tape-style). Repeats always fade out. |
| Ping-Pong | Echoes bounce left and right. |
| **Duck** | The effects back off while the beat hits and bloom in the gaps. Full but not muddy. |
| Width | Stereo width of the effects only. The dry beat is untouched. |
| Safe | Soft-limits the output so adding space never pushes you over 0 dB. |

Presets: Dark Space, Rage Wide, Underground Haze, Plugg Bells, Short Room Glue, Dub Throw, Master Polish (subtle), Huge Wash.

Tip: on the master keep SPACE around 30–50%. For big throws, put a second Grit Space on a mixer track with just the melody or vocal.

---

# Grit Riot

A 16-step sequencer that switches ten effects on and off in time with the beat. Put it on a melody, a drum bus or the whole beat.

**Steps:** click = on/off, drag up or down = how hard it hits, drag sideways = paint, right-click = erase.
**Names:** click = show its knobs, drag up or down = change its place in the chain. Sound passes from top to bottom, so Filter above Wreck sounds different from Filter below it.

| Effect | What it does | Knobs (every effect also has Mix) |
|---|---|---|
| Stutter | Repeats a tiny slice | Rate, Fade, Climb (each repeat goes up or down in pitch) |
| Reverse | Plays what just happened backwards | Size, Swell |
| Tape Stop | Slows to a halt over joined steps | Time, Curve |
| Half-Time | Half speed, an octave down, snaps back in time | Speed, Loop |
| Pitch | Jumps the pitch by whole semitones | Shift, Glide |
| Crush | Old-sampler grit | Bits, Rate |
| Wreck | Heavy distortion held near the original loudness | Drive, Fold, Tone |
| Filter | Left muffles, right thins out | Sweep, Reso, Move (sweeps across joined steps) |
| Gate | Chops the volume | Chops, Length, Smooth |
| Echo | Throws only the lit steps into a delay | Time, Repeat, Tone |

- **Chain** plays patterns in a row: A B, A A A B (a fill every fourth bar) or A B C D (64 steps). **Follow** keeps the screen on the pattern you hear. Or leave it on *Loop one* and automate **Pattern** in FL Studio.
- **Random Steps / Random Knobs** roll every effect that isn't locked. **Chaos** sets how wild. The dice on a row rolls just that effect.
- **Undo / Redo** cover steps, knobs, order and presets.
- **Low Safe**: everything below this skips the effects, so the 808 and kick stay solid. Turn it off on a melody or an 808 track.
- **Waveform**: your beat going in (top) and coming out (bottom), lined up with the steps.
- **Save** keeps your own presets in `Documents/Grit Riot/Presets`.
- **Safe** soft-limits the output at 0 dB. The plugin adds no latency.

23 presets: Full beat, Melody, Drums, 808 and bass, Fills and transitions. Fonts: Barlow Condensed and DM Mono (SIL Open Font License, included in `GritRiot/Assets`).

---

## Get the plugin files (free, no compiler needed)
1. Make a free GitHub account and a new repository. Upload everything in this folder (or replace the old files if you already set it up) (keep the `.github` folder; it's hidden on Mac, press Cmd+Shift+. to show it).
2. Open the **Actions** tab. The "Build Grit Bus" job runs on its own (about 5–10 minutes).
3. Click the finished run and download **GritPlugins-Windows** and/or **GritPlugins-macOS** from the Artifacts section at the bottom. Inside are zips for each plugin.

## Install
**Windows:** Copy `Grit Bus.vst3`, `Grit Space.vst3` and `Grit Riot.vst3` to `C:\Program Files\Common Files\VST3\`.

**Mac:** Copy `Grit Bus.vst3`, `Grit Space.vst3` and `Grit Riot.vst3` to `/Library/Audio/Plug-Ins/VST3/` (in Finder press Cmd+Shift+G and paste that path). Then run this in Terminal so macOS doesn't block them:
```
sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3 ~/Library/Audio/Plug-Ins/VST3 2>/dev/null; echo done
```

**FL Studio:** Options → Manage plugins → check *Verify plugins* → Find plugins. All three show up under Effects.

## Build it yourself (optional)
Requires CMake 3.22+ plus Visual Studio 2022 Community (Windows) or Xcode command-line tools (Mac).
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
JUCE is downloaded automatically. The plugins end up in `build/GritBus_artefacts/Release/`, `build/GritSpace_artefacts/Release/` and `build/GritRiot_artefacts/Release/`.

## Tips for the sound
- Flip **Listen: Phone** while adjusting **808 Drive**. Stop when you can hear the 808's pitch clearly on "Phone".
- If the 808 disappears on phone speakers, raise **808 Drive** before raising Sub.
- Use **A/B** with **Level Match** on to check you're actually making it better, not just louder.
- Raise **Punch** if the drums sound flat after you push **Clip**.
- Mix into it: put it on the master early and make beats through it.
- For distorted 808s, try **Grit** or **Crush** with Mix around 60–85%, then use Mud Cut so the distortion stays clear.
- Get loudness from **Clip**, not Output. Watch the CLIP meter: 3–6 dB of clipping is loud; past that the drums start to flatten.
- Turn **Glue** down if the kick stops punching through.

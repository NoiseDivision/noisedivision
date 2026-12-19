# SPOTLIGHT 1.0.0: what was checked

A one-knob vocal chain. Everything below is measured in-process on Linux (tests/EngineTest.cpp, tests/preset-check.py,
tests/sibilants, and the suite's tools/stress); the presets were then listened to in FL Studio before release.

## What is in it

The chain, in order: GATE (with breath reduction) > TUNE > clean-up (high-pass, de-plosive, two dynamic bands for mud and
harshness, resonance suppressor) > COMP (level riding, two in series, parallel compression) > TONE (body, mud, presence, air) > DE-ESS (sibilance band only) > HEAT > WIDTH (doubler) + SPACE
(reverb and delay, ducked by the voice) > level match > safety limiter (-1 dBFS).

- The knob: every preset stores how far each stage goes at 50 % and at 100 %. At 0 the plugin is the dry voice.
- Level independent: the voice is brought to a working level first and taken back at the end, so thresholds follow
  the voice. It needs about half a second of singing to find the level after playback starts.
- LEVEL MATCH: the processed voice is kept as loud as the dry one (K-weighted, a few seconds' average).
- LIVE: no latency (TUNE and the limiter's look-ahead are off). Otherwise the latency is 16 ms, reported to the host.
- ADVANCED: a trim per stage (-100 = off, +100 = twice the preset's amount; a positive trim also brings in a stage
  the preset leaves out), KEY (Auto listens to the voice), SPEED (tune), DELAY time, SPACE (three reverbs and six studios).
- Presets (44) change the character and reset the trims. The knob stays where it is.
- The lens: drag up/down, Shift = fine, wheel, double-click = default. Double-click the number to type a value.
  Trims: drag sideways, double-click = 0, double-click the number to type.
- A | B: two snapshots of all settings.

## Checks

- tests/EngineTest.cpp: the knob at 0 is the dry voice at the reported latency; LIVE has no latency; the reported
  latency matches the measured one on a voice; level independence; TUNE pulls a flat note in; the studio convolver
  against a direct convolution; every preset stays finite and in range; block sizes 512 and 37 agree; the host's
  bypass keeps the latency; mono tracks; a voice out of phase between left and right; HEAR WHAT IS REMOVED.
- tests/preset-check.py: every preset at 50 and 100 on the demo vocal: compression, de-essing, distortion, tone
  change and how loud the space is.
- tests/sibilants: the de-esser against a slow offline labeller, through dark and bright "microphones" and 20 dB
  quieter.
- tools/stress (with a memory checker): random settings, blocks of 1, 333 and larger than announced, a mono track,
  bad samples from upstream, saved and damaged state data, odd transport, audio on its own thread while the window
  opens and closes. No memory errors. Its latency check reads 6 to 27 samples off on noise: that is TUNE working on
  a sound with no pitch; on a voice the reported latency is right.

## Known limits

- TUNE moves the formants with the pitch (it reads a delay line faster or slower). Fine for corrections of a
  semitone or less; larger jumps will sound shifted.
- The limiter is a peak limiter, not a true-peak one.
- No user presets yet.

## Local checks (Linux)

    cmake -S . -B build -DSPOTLIGHT_TESTS=ON -DCMAKE_BUILD_TYPE=Release
    cmake --build build --target SpotTest SpotRender SpotShot
    build/SpotTest_artefacts/Release/SpotTest [vocal.wav]
    build/SpotRender_artefacts/Release/SpotRender in.wav out.wav "preset=MODERN POP AIR" amount=60

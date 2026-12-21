# SPOTLIGHT 1.1.0: what was checked

A one-knob vocal chain. Everything below is measured in-process on Linux (tests/EngineTest.cpp, tests/preset-check.py,
tests/sibilants, and the suite's tools/stress); the presets were then listened to in FL Studio before release.

## New in 1.1.0: the delay is RECALL's

- The delay in SPACE is now made of RECALL's engine (Source/RecallDSP.h, the same file as in plugins/RECALL): one pass of
  the machine a side, inside the ping-pong loop, so every repeat goes through the machine again and ages as it does in RECALL.
- **DELAY STYLE** in ADVANCED: Clean, Studio, Loop, Bucket, Ensemble, Rack, Dust, Diffuse (RECALL's eight).
- **DELAY LEVEL** in ADVANCED: Off to 150 %. The echoes on their own: the SPACE trim moves reverb and delay together, this
  moves only the delay, and brings one in on a preset that has none. A preset sets it (what was its fixed send: 30 to 80 %
  on the 19 delay presets, Off on the others). Double-click = the preset's level. Switched to Off, the delay is emptied.
- The drawer has a second row: KEY, SPEED and SPACE on one, DELAY, DELAY STYLE and DELAY LEVEL on the next.
- The 19 presets that use the delay each have a style (and an age): Studio for the slaps, Loop for the dirty ones, Bucket
  for the far-back ones, Rack for the polished pop and trap ones, Diffuse for the washes, Dust for the ad-lib throw,
  Ensemble for the chorus stack, Clean for the glass top line. The other 25 start on Studio.
- What comes back is kept clear of the voice: nothing under 250 Hz, and a top that suits the machine (6.5 kHz on Clean,
  9 to 10 kHz on Studio, Ensemble and Rack; Loop, Bucket, Dust and Diffuse bring their own).
- **Found on the way:** in 1.0.0 the delay's own filters (300 Hz to 4.8 kHz) were never switched on; their set-up sat
  inside a comment. So the 1.0.0 delay repeated the full band above the 420 Hz send filter. The same line held the
  9 kHz low-pass after the plate/room/hall reverb, which was therefore never on either. The reverb is left as it was
  released (it is what was listened to); only the dead code is gone.
- Measured, the loop on its own, a short burst of hiss, 1/4 at 150 bpm, feedback 0.4, the share above 4 kHz in repeat 1
  and in repeat 4: 1.0.0 -0.7 / -0.7 dB (every repeat the same); Clean -3.3 / -6.4; Studio -2.3 / -3.8; Loop -4.0 / -9.1;
  Bucket -13.6 / -14.3; Ensemble -4.2 / -7.0; Rack -2.1 / -3.5; Dust -2.6 / -5.6; Diffuse -2.1 / -4.0.
- On the real dry vocal the first echo of every style is within 1 dB of the 1.0.0 echo, so the presets' delay levels stand.
- No latency added (768 samples as before). Nothing is left sounding 20 s after the voice has gone, in any style.
- Projects saved with 1.0.0 load, with the delay on Studio; they do not sound as they did.

## Fixed in 1.1.0: a click on the first play

- A fresh plugin that started playing in the middle of a sound clicked, and the voice was then held down for about half a
  second. The second play was fine. 1.0.0 has it too.
- Cause: the level finder. Its smoothed level needs some 30 ms to rise; while it was still low the voice was taken for a
  very quiet one and turned up by up to 50 dB (the gain had even crept all the way up during any silence before the first
  note). The first milliseconds hit the compressors and the limiter at full scale.
- Now the first 50 ms of sound run at the gain of a normally recorded voice (only turned down if the peaks already say it
  is a loud one); then the level is known and the gain goes there over a few milliseconds.
- Measured on a real dry vocal, playback starting mid-phrase, all 44 presets, the largest step between two samples in the
  first 0.4 s: 1.0.0 0.183 on average (0.241 at worst) on the first play against 0.046 on the second; 1.1.0 0.043 on
  average (0.071 at worst) on the first play. Where singing starts softly after silence there was no click before either.
- Not changed: after a fresh start the first word can still be a little quieter than on the second play, until the level
  is found (about half a second of singing).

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
  the preset leaves out), KEY (Auto listens to the voice), SPEED (tune), SPACE (three reverbs and six studios), DELAY time, DELAY STYLE, DELAY LEVEL.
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

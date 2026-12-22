# Noise Division v2.39.0

Two new plugins: TARE, a gain and stereo utility for the start of a chain, and VERDICT, which hears the whole song before it cuts a resonance. And a tidier website menu.

## TARE 1.0.0 (new)
- **TARE.** Press it, play the loudest part of the track, press again or stop: TRIM is set so the track sits on TARGET, read as PEAK, VU or LUFS. One fixed gain, nothing rides afterwards. Pressing it again puts TRIM back to 0 first, so the track is weighed afresh.
- **BALANCE or STEREO PAN, WIDTH**, and **IN PHASE**, a spirit level for mono that sits in the middle from +0.9 up.
- **BASS MONO** from the sum, one side, or **ALIGNED** (opposed lows are turned round first, so the bass keeps its level), with **HEAR** for the lows alone.
- **FLIP CHECK** finds the polarity and timing against a sidechain track; **APPLY** sets them.
- **MATCH PAIR**: one TARE before a chain, one after; the second plays the chain back as loud as it went in. HOLD for a bounce.
- **MONITOR**: LEFT, RIGHT, MONO, SIDE and DIM, never saved. Polarity per side, SWAP, MONO, MUTE, DC, LOW CUT, HIGH CUT, DELAY earlier or later, MUTE ON STOP.
- 13 presets, A / B, undo, hover help, a light and a dark look. Latency: zero (a negative DELAY is reported as latency).

## VERDICT 1.0.0 (new)
- **Hears the whole song** through the DAW, or reads a dropped bounce, and remembers where each resonance lives.
- **Exhibits**: every find with its frequency, note, how sure it is and why. **The line** decides what is cut: lower up high, stricter in the low end. Your own ON or OFF overrules it; several exhibits can be set at once (Ctrl- and Shift-click).
- **Cuts that fit the ring**: WHEN IT RINGS, TAIL ONLY, STEADY, and FOLLOW for a tone that drifts. Each only in its parts of the song.
- **BALANCE**: verdicts on the song's tone (against tonal balance, modelled on the EDM range; its parts against the whole; what its loudest peaks have in common), with EASE, LIFT and TILT. Slow, broad, the level held, nothing below 150 Hz equalised unless you allow it.
- **Zero latency and no pre-ringing**; **PEAK GUARD** turns the output down by exactly what the cuts add to the sample peaks, and keeps that with the project.
- WHAT THE CUTS COST, HEAR WHAT IS REMOVED, HEAR IT, BYPASS LEVEL-MATCHED, nine track types, A / B, undo, hover help, a light and a dark look. The window remembers the view you left open.

## Website
- Pages, manuals and share images for TARE and VERDICT. TARE's page has before/after players for the preset WIDER, BASS IN THE MIDDLE and for every monitor button and HEAR; VERDICT's has a video of a finished song analysed and balanced.
- The Plugins menu and the footer list the plugins in sections (Loudness, One knob, Drums, Low end, Heat, Mixing, Space, Metering), in smaller type.
- tools/render: TARE's players (tare_demos.py), and the video tool can pass a property and wait for background work (VERDICT reads its bounce first).

## How it was checked
- plugins/TARE/tests: 30 plugin checks and 19 engine checks, all pass (the engine also with ASan and UBSan). pluginval at strictness 10 on the Linux VST3: SUCCESS.
- plugins/VERDICT/tests: 43 plugin checks, 15 cutting-engine checks and 16 balance checks, all pass (the engines also with ASan and UBSan). pluginval at strictness 10 on the Linux VST3: SUCCESS.
- tools/stress: VERDICT 29 of 29 ok; TARE 28 ok and one finding by design (a negative DELAY reports latency). No memory findings.
- Both plugins were tried by the developer in a DAW before this release.
- The pages were opened in a browser at desktop and phone width: no errors, no sideways scroll, and the download buttons point at the release files.

Not checked: either plugin on a Mac, and the installers before this release build. The demos are rendered and measured, not listened to by the tools.

## Push order
New plugins: the tag v2.39.0 is pushed first; main follows once the release build has finished.

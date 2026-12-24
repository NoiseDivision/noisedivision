# Noise Division v2.42.0

Every plugin in the suite was measured against the leading dance-music mastering principles: what its phase does to the peaks, whether anything sounds before a hit, mono lows, mono fold-down, DC, true peak and level. This release fixes what those measurements found.

## TARE 1.1.0
- **BASS MONO that leaves mono sound alone.** SUM used to split the whole signal with a crossover and put it back together, and that turned the phase of everything around the frequency, mono sound too: the peaks of a buzzy voice came out up to 5.8 dB higher, of a saw bass 1.7 dB. SUM now takes away only the stereo part (the side) under the frequency. The middle passes untouched: a mono sound comes out identical to the bit, and no peak is raised.
- **New: SHELF.** A fifth BASS MONO mode that turns the stereo part under the frequency down by a **DEPTH** you set (0 to -24 dB, default -12 dB) instead of taking it away: narrower lows that keep a little width. The middle passes untouched here too.
- **DC filter, gentler.** It removes a standing offset just as fully, but no longer turns the phase of the bass: the peak cost on a saw bass went from 0.92 dB to 0.14 dB.
- **Old projects** open with the same settings. With SUM, a stereo sound near the frequency sounds slightly different, because the middle is no longer phase-turned. LEFT, RIGHT and ALIGNED work as before.

## BASSYNCER 1.0.2
- **Fix: FOCUS latency.** When FOCUS was switched on between the host preparing BASSYNCER and the first audio block (some hosts restore a project in that order), the latency told to the host stayed at MIX's, and the FOCUS output played about 47 ms late against the rest of the track. The latency now always follows the mode BASSYNCER is in.
- **Presets:** Kick revive, Snare control and Snare punch are gone. BASSYNCER is for blending basses in phase and for low-end control, not for drums. 15 factory presets now, 10 of them for FOCUS. Projects that used one keep their sound: a preset only sets controls.

## SHEAR 1.2.0
- **New: LINEAR PHASE** (next to LEVEL MATCH), for SHEAR BY BAND. The cuts between the slices move no phase, so splitting a bass or a voice raises none of its peaks before a limiter. Off by default. It adds about 53 ms of latency, which your DAW makes up for. Leave it off on drums: a linear-phase split rings before the hits.

## ALLOY 1.1.1
- **DRUM BUS · TIGHT & MODERN** no longer switches LIN on: on a drum bus a linear-phase cut rings before every kick (measured -27 dB under the hit, now -63 dB), and it lowered no peaks there.
- **LIN · CLEAN LOW END** now says it is for bass and buses, not drums. **DRUM BUS · ROOM TAMER**'s description no longer says LIN (it never used it).

## Website
- The pages and manuals of TARE, BASSYNCER, SHEAR and ALLOY: the new controls, the presets and the versions. TARE's pictures show the new BASS MONO row.

## How it was checked
- **Phase:** tools/stress `phase` measures each plugin's response and compares it with the same curve in linear phase, on a kick, kick + bass, a saw bass, a voice-like buzz and music. TARE's SUM and SHELF: 0.00 dB on every sound at 60, 120 and 250 Hz (before: up to +6.1 dB).
- **Pre-ringing:** tools/stress `prering` (new) plays isolated kick, snare, hat, click and plosive hits after silence, lines the output up by the reported latency, and measures the sound before each hit. Nothing before the hit in TARE, ALLOY's drum presets, SOLID, SNAPLINE, CHAINR or PEAKSLAYER.
- **Principles:** tools/stress `principles` on every TARE feature: no DC added, no side made in mono lows, no mono loss, 0.00 % distortion at 50 Hz.
- **TARE's own tests:** tests/EngineTest all pass, with two new checks (a mono buzz passes SUM and SHELF identical to the bit; SHELF turns the side down by -11.9 dB at 30 Hz with DEPTH -12 and leaves 2 kHz alone). tests/EngineFuzz: 9,000 blocks at six sample rates, all finite. tests/PluginTest: all pass.
- **pluginval** at strictness 10 on the Linux VST3, three random seeds each: TARE, BASSYNCER, SHEAR and ALLOY all SUCCESS.
- **tools/stress (ASan):** BASSYNCER 29 of 29 ok, ALLOY 29 of 29 ok. TARE 28 ok and one known finding (a negative DELAY reports latency: that is how it moves a track earlier). SHEAR 28 ok and one finding that is not new: at two TEXTURE settings the measured delay is 4 samples more than reported. The released SHEAR 1.1.1 behaves identically at those settings: the sound starts on time and the distortion type puts its peak 4 samples later.

Not checked: any of this in a DAW, on Windows or a Mac. Everything was measured, not listened to. TARE's annotated overview picture in the manual still shows the BASS MONO row without SHELF.

## Push order
Main was pushed first. Make the tag v2.42.0 on main from github.com (Releases, Draft a new release), which starts the release build.

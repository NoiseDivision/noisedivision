# Noise Division v2.38.0

A new plugin: RECALL, a delay with eight machines inside, in which every repeat ages again.

## RECALL 1.0.0 (new)
- **Eight machines.** CLEAN (a modern digital delay), STUDIO (a fast studio tape), LOOP (a slow tape loop), BUCKET and ENSEMBLE (dark and bright analogue chips), RACK and DUST (early 12-bit digital) and DIFFUSE (each repeat smears further, towards a reverb).
- **Repeats that age.** Every repeat goes through the machine again, so the third echo is the first one aged twice more, not the first one quieter. **AGE** runs the machine from nearly new to worn out.
- **THROW.** AUTO echoes only the end of each phrase. **LEARN** plays the track through once and notes where every phrase ends, so the whole last word is thrown, on time, and breaths are left alone. **CUT** ends a throw when the singing starts again. HOLD echoes only while you hold the THROW button. **KILL** empties the delay at once.
- **CLEAR.** The echoes step back only in the frequencies where the sound is playing, and return in the gaps. A sidechain track is given room too.
- **Six repeats you can see.** The strip shows the sound now and six repeats as copies that fade the way the style fades them. Drag one for time and repeats; INSPECT stops the delay and gives single repeats their own level, pan and mute.
- **REVERSE, FREEZE, PING-PONG**, a different time on the right side, SWING, FEEL and ACCENT, WIDTH, MOD, filters and DRIVE inside the loop.
- **REPEATS up to 105 %**: over 100 % the echoes build and sing without getting dangerously loud. In every style they die away again below that, and stopping the song empties a delay that could never end.
- SEND for a bus, DELTA, ECO (about a third of the processor load), A / B, undo, hover help, 61 presets by job with arrows to step through them.
- Latency: zero.

RECALL's engine is the one SPOTLIGHT's delay has used since 1.1.0 (plugins/SPOTLIGHT/Source/RecallDSP.h is the same file).

## Website
- A page, a manual and a share image for RECALL, with video demos: a vocal throw, AGE from new to worn, dub echoes on drums, keys and a lead. RECALL is first on the home page, in the "Rooms and echoes" group with AZIMOTH, and in the suite download.
- tools/render/video: RECALL added; a demo can now give the song's tempo ("bpm=145" among its settings), so tempo-synced plugins land in time with the clip.

## How it was checked
- plugins/RECALL/tests: 28 measured checks of the plugin (block sizes, state, bypass, mono, bad input, all presets at three sample rates, LEARN, CUT, LEVEL, KILL, echoes that end), all pass; the engine's own character test and a fuzz run with a memory checker.
- tools/stress: 29 of 29 ok, no findings.
- Built as VST3 and standalone on Linux. A test build on GitHub built the VST3 on Windows and the VST3 and AU on macOS and ran the plugin's checks there: all pass on both.
- The page was opened in a browser at desktop and phone width: no errors, no sideways scroll, and the download buttons point at the release files.

Not checked: on a Mac by ear, and the installers before this release build. The demos are rendered, not listened to.

## Push order
New plugin: the tag v2.38.0 is pushed first; main follows once the release build has finished.

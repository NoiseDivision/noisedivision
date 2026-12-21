# Noise Division v2.35.0

MERGE gets a per-layer editor, a generated sub, and a cleaner front.

## MERGE 1.1.0
- **EDIT every layer.** Each layer has an EDIT button that opens its own controls in the lower half of the window:
  - four lines you draw over a picture of the layer: **LEVEL**, **PITCH** (24 semitones up or down), **FILTER** (4 octaves either side of the cutoff) and **DRIVE** (how much of it over time);
  - a **filter**: low pass, high pass, band pass or notch, with CUTOFF and RESO;
  - **drive**: SOFT, HARD, FOLD or CRUSH. The layer's peak stays where it was;
  - a three-band **EQ**, **PAN**, and the layer's own **transient shaper** (ATTACK, PUMP, SUSTAIN, SPEED).
  The edit is done before the layer is aligned and matched, so everything else in MERGE works on the edited sound.
- **ALL / FRONT / BODY** on each layer: use only its first moments, or only what follows. **HAND** sets where they change over. One sample's click on another's weight.
- **+ SUB**: a low tone made from the lead, at its note, as loud as its low end, starting in phase with it.
- **TUNE TO LEAD**: a layer within 2 semitones of the lead's note (in any octave) is put onto it, so the bodies don't beat.
- **VEL**: how much MIDI velocity lowers the hit. 100 % is as before.
- **Nothing sounds before the hit.** In 1.0.0, CATALYST, FOCUS and the bands' ATK and SUS could put a faint ring just before the attack. Measured before the attack, relative to the peak: two layers with CATALYST at its default -24.6 dB before, -53.0 dB now; the worst case (FOCUS 100 %) -13.3 dB before, -39.9 dB now.
- With 7 or 8 layers the file names no longer run into the controls.
- **Your projects**: the new features start off. A 1.0.0 project sounds the same after the attack unless it uses the bands' ATK or SUS, which are close to before but not identical.

## Website
- MERGE page and manual updated for 1.1.0: new main picture, numbered overview, a "Layer EDIT" section in the controls, and three pictures of the edit panel.

## How it was checked
- 59 measured checks of the engine and the plugin (plugins/MERGE/tests), also with a memory checker: all pass. The figures are in plugins/MERGE/TESTING.md.
- tools/stress: 27 ok and 1 finding (host bypass), which 1.0.0 has too.
- Built as VST3 on Linux.

Not checked: by ear, in a DAW, on Windows or macOS. Build it locally and listen before pushing the tag.

## Push order
Unzip after v2.34.1. MERGE changed: push the tag v2.35.0 first, wait for the release build, then push main.

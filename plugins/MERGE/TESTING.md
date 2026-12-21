# MERGE 1.1.0: what was checked

A drum layering instrument. Everything below is measured in-process on Linux (tests/EngineTest.cpp, 59 checks, and the
suite's tools/stress). It has not been listened to, run in a DAW, or built on Windows or macOS before this release: the
release build is the first.

Build and run the checks: `cmake -S plugins/MERGE -B build -DMERGE_TESTS=ON`, then build `MgTest` and run it. It prints
one line per check and returns the number that failed. `MgShot <folder>` renders the window to PNGs
(`MgShot <folder> release` makes the pictures for the website and the manual).

## What changed since 1.0.0

- **Nothing sounds before the hit.** A layer's phase rotation (CATALYST), its cut out of a band (FOCUS) and a move by
  part of a sample all ring before the attack as well as after it. Up to just before its own attack, each layer is now
  taken as it was. No delay, no new control.
- **SHAPE** (the bands' ATK and SUS) is applied with moving shelves instead of on split bands, for the same reason.
- **EDIT** per layer: four drawn lines (LEVEL, PITCH, FILTER, DRIVE), a filter, drive, a three-band EQ, pan and a
  transient shaper.
- **ALL / FRONT / BODY** per layer, with HAND for the handover.
- **+ SUB**: a generated low tone that follows the lead.
- **TUNE TO LEAD**, and **VEL** for MIDI velocity.

## Measured

Level before the attack, relative to the hit's peak (window ends 0.5 ms before the lead's attack):

| Case | 1.0.0 | 1.1.0 |
|---|---|---|
| Two layers, CATALYST 80 % (default) | -24.6 dB | -53.0 dB |
| CATALYST 100 % | -23.7 dB | -52.1 dB |
| FOCUS 100 %, the snare owning BODY (worst case) | -13.3 dB | -39.9 dB |
| Defaults, three layers | -33.3 dB | -50.3 dB |
| Defaults + SHAPE (BODY attack -6, PUNCH attack +6) | -16.2 dB | -52.0 dB |

After the attack, 14 cases without SHAPE were compared with the 1.0.0 engine sample by sample: the largest difference
is -134 dB of the peak. With SHAPE the bands' effect is close to 1.0.0's but not identical (BODY +6: +5.4 dB against
+5.5; CRACK +9: +7.9 against +8.5).

From MgTest:

- TUNE TO LEAD: a layer 0.84 st above the lead is moved -0.84 st; where the two notes used to cancel (150 to 250 ms)
  the level goes from -21.3 to -8.4 dB. A layer 3.7 st away is left alone. An octave apart counts.
- FRONT and BODY cut from one sample add back to that sample (difference below -100 dB). A FRONT is silent once the
  handover is over, a BODY until it starts.
- SUB at 0 dB under a 55 Hz hit: 55 Hz rises 5.9 dB (6 would be a perfect double), nothing before the attack, and it
  dies away with the lead. Under a 190 Hz hit it sits at 47.5 Hz. FOCUS 100 % with another layer owning BODY does not
  push it out.
- EDIT: with nothing switched on a layer comes out bit for bit as loaded. LEVEL half-way down is -12.0 dB. PITCH +12 st
  turns 1 kHz into 2 kHz and leaves the attack where it was. Low pass and high pass at 700 Hz: about -34 dB two and a
  half octaves away. RESO 100 %: a 20.1 dB peak. EQ MID +6: +6.0 dB at 1 kHz. DRIVE keeps the layer's peak within
  0.1 dB at 24 dB of drive. PAN hard left empties the right channel.
- The layer's transient shaper does to one layer what the master shaper does to the whole sound (front +4.8 dB, tail
  -6.0 dB in both).
- A project brings back every layer's EDIT, FRONT / BODY, the SUB and the new settings, and sounds the same.
- VEL 100 %: a note at a quarter velocity is -18.0 dB, as in 1.0.0. 0 %: full level.
- The new settings start off, so a 1.0.0 project gets none of the new features until they are switched on. The change
  before the attack, and SHAPE's, apply to it.

MgTest was also run under AddressSanitizer and UndefinedBehaviorSanitizer: 59 pass, no reports.

tools/stress: 27 ok, 1 finding. The finding ("host bypass at 40 random settings") is the same with the 1.0.0 engine and
has not been looked into.

## Known limits

- A SUB sits at one note. Under a kick whose pitch falls it can beat against the tail; its TUNE or its LEVEL line is
  the fix.
- ALIGN moves an exact copy of the lead by about half a sample (0.01 ms). It is the same in 1.0.0 and only matters for
  duplicates.
- The lines in EDIT are straight between points. Four filter types and four drive types.
- There is no solo while a layer is being edited: mute the others with M.
- Of the edit panel's mouse handling, dragging a point is exercised by a simulated drag in `MgShot` (it prints "drag: ... (ok)"). Adding and removing points by double-click are not.

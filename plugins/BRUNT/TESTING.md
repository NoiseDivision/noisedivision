# BRUNT: what has been checked, and how

Nothing here was judged by ear. The checks are measurements on a made-up drum loop (`tests/Common.h`), run on Linux.
A local Windows build has been run by the author; macOS and the AU have not.

## Engine tests (`-DBRUNT_TESTS=ON`, target `BrTest`): 49 pass
- Silence in gives exact silence out; a NaN or an infinity from upstream does not stick.
- Latency: 96 samples (2 ms) at 48 kHz, reported, and a click comes out exactly that late. Look-ahead off: no
  latency reported and none measured, and SNAP still adds peak-to-average (15.0 to 17.2 dB).
- One line (SPLIT OFF, the default): with a flat line the output is the input sample for sample, 96 samples later.
  SNAP on the one line raises peak-to-average from 15.0 to 17.9 dB. PUNCH 60 works on the whole sound (the top
  changes by 6.9 dB, against 0.1 dB with two lines). Hits set to be found in one band are found in the whole sound.
  The switch and its line survive save and reload.
- Two lines (SPLIT on; two shelves whose gains follow the lines, no band split in the signal): with flat lines the
  output is the input, 96 samples later (largest difference 0), DELTA is silent, and a 90 Hz tone keeps its level
  and is 0.00 ms late. Both lines at +6 dB: every sample of the hit is 6 dB up (largest error 0.001 dB). The high
  line raised by 12 dB brings 0.4 dB of low end with it.
- The two lines do what they say: SNAP raises peak-to-average (15.0 to 17.1 dB), SOFTEN lowers it (to 13.0 dB),
  LONGER adds 1.2 dB of body with the peaks where they were. 32 hits found in 8 s of the loop.
- HITS: with +12 dB drawn on both lines, the kick gets it in ALL and LOUD and nothing in QUIET; a hi-hat gets it in
  ALL and QUIET and 1 dB in LOUD.
- PUNCH 60 % makes the low end 3.5 dB louder and changes the top by 0.1 dB; AIR 60 % makes the top 4.0 dB louder
  and leaves the low end alone.
- CLIP-SAFE SOFT and HARD: pushed 12 dB into a -3 dB ceiling, the peak is -3.00 dBFS.
- Where the hits are found: in the low end only, 24 hits (kicks and snares, no hats) instead of 32; in the
  sidechain, a steady bass note ducks when another track's drums hit. Hear only LOW BAND takes the top down by
  18 dB (by a rough measure).
- LEVEL MATCH with +9 dB drawn on everything: the result is within 0.1 dB of the unshaped level.
- The kept hits: a kick is among them, it starts 10 ms into its kept stretch, and redrawn through the lines the
  click of the KICK, MORE CLICK preset (first 30 ms, the window's high view) comes out 4.3 dB louder.
- The presets: 14 with one line (one the empty default), 12 with two; each switches to its own number of lines and
  has only its own lines drawn. MORE ATTACK and A LOT MORE ATTACK raise peak-to-average (15.0 to 17.8 and 19.4 dB),
  SOFTER ATTACK and PUSHED FURTHER BACK lower it (11.5 and 11.7 dB). The kick's tail: LONGER BODY +4.0 dB, SHORTER
  AND TIGHTER -8.0 dB, CUT THE TAIL OFF -14.0 dB.
- 44.1, 96 and 192 kHz with blocks of 333 samples; a mono track; the lines, knobs and preset name survive save and
  reload; all 26 factory presets load.
- A conventional crossover (two filtered bands) was built, measured and removed; what it did is in
  `MANUAL-NOTES.md`.

## Window (`BrShot <folder>`, needs a display or xvfb)
Renders the window to PNGs (the FULL, LOW and HIGH views, and the dark look), shows the same frozen hit before and after a knob and two dots are moved, and checks that
UNDO takes a moved dot back.

## Stress run (`tools/stress`, with the memory checker)
29 ok, 0 findings.

## Not done yet
- Listening, on real drums: the hit detection (SENSE), the LOUD / QUIET boundary and every preset. A local Windows build
  has had a first listen by the author ("very good"); nothing has been tuned from it.
- The frozen picture redraws one hit on its own; in the track, PUNCH also remembers the hits before it.
- The release build (Windows and macOS, VST3, AU and the app) is made by GitHub for the first time with v2.36.0. The AU
  and macOS have not been run at all.
- User presets can be saved and loaded, not yet renamed or deleted from the plugin.

## CPU and memory (`BrBench`, Release, Linux, one core of the build machine)
Processing a second of sound takes this share of that second:
- One line, flat: 0.13 %. Two lines, flat: 0.14 %. Two lines, SNAP: 0.17 %.
- Two lines, SNAP with PUNCH 60 and AIR 60: 0.65 %. Everything on (PUNCH 100, AIR 100, HARD clip, MATCH): 0.72 %.
- One line, SNAP with PUNCH 60: 0.37 %.
- Memory held by one instance: 1.8 MB (6.2 MB at first, 3.4 MB after the first optimisation pass). No allocations
  on the audio thread.
What the two optimisation passes changed: decibel maths with exp and log instead of pow and log10; between hits
the gain is exactly 1 and is not worked out (with two lines the shelves are left out altogether once they have rung
out); AIR's filters do not run while AIR is at 0; PUNCH's constants are worked out only when the knob moves; the
sound is no longer carried as two bands (two delay lines instead of four); the 48 kept hits are stored once, as
16-bit samples, instead of as two bands.

## Bug check of the final version
- Both engines compiled with `-Wall -Wextra -Wshadow -Wconversion`: no warning that points at a fault.
- `BrTest` built with the address and undefined-behaviour checkers (`-fsanitize=address,undefined`): 49 pass, no
  report. The stress run (address checker, window included) is clean: 29 checks, no findings.
- Found by reading the code, and fixed: the hand-over of a line from the window to the audio thread could in
  principle give the audio thread a half-written line if two changes landed within nanoseconds (each copy now
  carries a count the reader checks); the filters that find hits in one band, and AIR's filters, now start empty
  when they are switched in instead of from stale contents; the window's redraw now runs with denormals off.
- Found and written down, not changed: HITS set to LOUD or QUIET judges a hit by its first 2 ms, so with AHEAD off
  it has only the first instant to go on (see `MANUAL-NOTES.md`).
- Not checked by these tools: the window's code under the undefined-behaviour checker, any DAW, Windows, macOS.

Drawing (`BrShot <folder> perf`): the hit window takes 3.1 ms at 100 % and 6.3 ms at 200 %, and is redrawn only
when a new hit arrives or something is changed, not on a timer.

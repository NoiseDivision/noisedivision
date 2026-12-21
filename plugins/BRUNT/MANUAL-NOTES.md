# BRUNT: notes for the manual

Background for the manual (docs/manuals/BRUNT-User-Manual.pdf, written from scripts/site/content.py): the measurements
behind what it says about SPLIT.

## SPLIT: one line or two

Click the SPLIT button in the top row. BRUNT starts with it off. Every figure below is measured, with AT at
180 Hz; none of it has been judged by ear yet.

| | SPLIT OFF (the default) | SPLIT on |
|---|---|---|
| Lines | one, for the whole sound | two: the low end and the top |
| How the lines act | a gain on everything | the gains of a low shelf and a high shelf |
| With nothing drawn | output = input, exactly | output = input, exactly |
| Both lines the same | (one line) | a plain level change, exactly |
| Latency | 2 ms (0 with AHEAD off) | the same |

### SPLIT OFF: one line
One line shapes the whole sound. Nothing sits between the input and the output but the 2 ms look-ahead.

Problems:
- The click and the thump of a hit cannot be shaped differently. Raising the front raises all of it.
- PUNCH works on the whole sound, not on the low end alone. It thickens and saturates the top as well and is a much
  stronger effect: at 60 % the top end of a test loop changed by about 7 dB, against 0.1 dB with SPLIT on.
- Finding hits "in the lows only" or "in the highs only" is not available; the whole sound is used.

### SPLIT on: two lines
Despite the name on the button, the sound is never cut into bands. The low line is the gain of a low shelf and the
high line the gain of a high shelf, both at the AT frequency, and the gains move with the lines: an equaliser that
follows what you drew. This is the approach FabFilter (Pro-MB's Dynamic Phase mode) and Sonnox (Oxford Envolution)
describe for their own tools. The two-line factory presets use it.

- Nothing drawn: the output is the input, sample for sample. (A shelf at 0 dB does nothing.)
- Both lines the same: every sample moves by exactly that many dB, a plain level change.
- A 12 dB move on one line, measured at each frequency:

| Drawn | 60 Hz | 90 Hz | 180 Hz | 360 Hz | 720 Hz |
|---|---|---|---|---|---|
| High line +12 dB | +0.1 | +0.9 | +5.7 | +11.0 | +11.9 |
| High line -12 dB | -0.1 | -0.9 | -5.6 | -11.0 | -11.9 |
| Low line +12 dB | +11.9 | +11.1 | +6.4 | +1.0 | +0.1 |
| Low line -12 dB | -11.9 | -11.1 | -6.3 | -1.0 | -0.1 |

Problems:
- At the AT frequency itself a line does half of what it says (in dB), and the two lines blend into each other
  over about an octave on each side. AT at 180 Hz means "fully the low line below 90 Hz, fully the high line above
  360 Hz".
- While the two lines differ, the phase turns around the AT frequency, as in any equaliser. It is gone again when
  the lines are back together. Running BRUNT in parallel with the dry track is therefore safe while nothing is
  drawn, and less so in the moments a hit is being shaped; MIX inside BRUNT is the better way.
- The shelves' gains can move fast (a steep jump in a line is followed within 0.3 ms). That is how every dynamic
  equaliser works, but very steep jumps on low frequencies are the place to listen for a click or a thud. Not yet
  judged by ear.
- The LOW and HIGH views and the LOW BAND / HIGH BAND listen buttons are aids: the window and the listen buttons
  take the sound apart with their own filters, for the picture or for your ears. Those bands do not exist in the
  signal that goes out.
- PUNCH takes the low end out with a low-pass, fattens it, and adds back only what it changed. At 60 % it makes the
  low end 3.5 dB louder and changes the top by 0.1 dB.

### Why BRUNT has no conventional crossover
A conventional two-band split (a 24 dB per octave Linkwitz-Riley crossover, each band multiplied by its line) was
built, measured and removed. It is worth a paragraph in the manual, because most multiband tools work that way.

- It kept the level at every frequency but turned the phase through the split frequency, so with nothing drawn the
  low end still came out late: 2.5 to 2.8 ms at 40 to 180 Hz, 0.9 ms at 1 kHz, 0.2 ms at 5 kHz. On a kick the
  click stayed where it was and the thump arrived about 2.7 ms after it.
- Peaks moved: 1 dB lower on a test kick, 0.4 dB higher on a test snare, up to 4 dB higher on a 60 Hz square wave.
- Run in parallel with the dry track, it partly cancelled around the split frequency at all times.
- It did not keep the lines further apart than the two shelves do. High line +12 dB: +0.5 dB at 60 Hz and +7.8 dB at
  180 Hz, against +0.1 and +5.7 dB for the shelves.
- An earlier phase-free attempt (the high band as "the input minus a low-pass") was exact with nothing drawn but
  let the lines spill badly: high line +12 dB lifted 60 Hz by 5.9 dB, and low line -12 dB cut 60 Hz by only 6.1 dB.

### Which to use
- Plain transient shaping: SPLIT OFF.
- Different shapes for the low end and the top: SPLIT on.

### The presets
Each factory preset switches SPLIT to what it was drawn with.

- **ONE LINE (SPLIT OFF), 13 presets plus the empty default:** MORE ATTACK, A LOT MORE ATTACK, SOFTER ATTACK,
  PUSHED FURTHER BACK, LONGER BODY, SHORTER AND TIGHTER, MORE ATTACK LESS TAIL, ROUNDER, MORE ROOM, CUT THE TAIL
  OFF, GHOST NOTES UP (quiet hits only), LOUD HITS ONLY MORE SNAP, BRIGHTER HITS (with AIR). None uses PUNCH, because
  with one line PUNCH works on the whole sound.
- **Two lines, 12 presets:** the kick, snare, loop, bass, guitar and pluck presets.

Measured on a test drum loop (peak-to-average 15.0 dB before): MORE ATTACK 17.8 dB, A LOT MORE ATTACK 19.4 dB,
SOFTER ATTACK 11.5 dB, PUSHED FURTHER BACK 11.7 dB. The kick 120 to 240 ms after it starts: LONGER BODY +4.0 dB,
SHORTER AND TIGHTER -8.0 dB, CUT THE TAIL OFF -14.0 dB. None of the presets has been tuned by ear.

### For both
- HITS set to LOUD or QUIET needs the look-ahead to tell them apart: it judges a hit by its loudest moment in the
  first 2 ms. With AHEAD off there is nothing to look at but the hit's very first instant, so the choice is less
  reliable. Keep AHEAD on when using LOUD or QUIET.
- The one line and the two lines are kept separately; switching SPLIT does not lose either.
- AT sets the frequency where the two shelves meet, 60 to 1,000 Hz.
- PUNCH works on the low end with SPLIT on, and on the whole sound with SPLIT off.

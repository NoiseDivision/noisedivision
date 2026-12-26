# Noise Division v2.47.0

## PEAKSLAYER 1.3.0
- **LONG LOWS: the clip band reworked for short tops and long lows.** The switch at the left of the clip band bar (LONG LOWS / SPLIT) chooses how it works; LONG LOWS is the default.
  - **How it works.** The left handle (HPF) says where the lows end, but nothing is split off. A filter only measures how far the lows alone would go over the clip line. A look-ahead gain (2 ms ahead, 40 ms to let go) then turns the whole sound down by that much, aimed 1 dB under the line. So a bass note is lowered instead of squared, and the clipper takes what the tops still put over: short and fast.
  - **No added peaks or phase turn.** The clip lands on the sound's real peaks, and nothing filters the sound, so the peaks don't come out higher than they went in.
  - **The right handle** (LPF) has no part in LONG LOWS: the tops are all clipped.
  - **Latency:** 2 ms more while the HPF is on.
- **SPLIT** is the clip band as it was: only the band between the handles is clipped, and the rest passes unclipped. Sessions and presets from before 1.3 open in SPLIT and sound the same.
- **With the clip band at its default (HPF off), PEAKSLAYER is exactly 1.2.2.** Checked sample by sample against 1.2.2, with the same latency, in all four modes (CLEAN, DRUMS, MASK, SLAY): with HQ off, with a SMOOTH ceiling, SAFE, MIX 60 %, and in SPLIT with a band set.

### Measured
Input pushed 6 dB (INPUT +6), test sounds peaking at −1 dBFS, DRUMS mode. The first number is how much the peaks moved against the loudness (dB, lower is tighter); the second is the output true peak (dBTP).

| Clip band | Saw bass 56 Hz | Voice 147 Hz | Kick + bass | Drum loop | Mix | 60 Hz tone 6 dB over, harmonics |
|---|---|---|---|---|---|---|
| Full band (default) | −2.59 / +0.96 | −1.08 / +0.71 | −4.41 / +0.08 | −1.08 / +1.19 | −2.93 / +1.68 | 33.5 % |
| SPLIT, 120 Hz and up | +0.62 / +5.20 | +0.98 / +4.90 | +0.04 / +4.91 | −0.14 / +4.49 | −0.65 / +4.25 | 0.1 % (the lows not held at all) |
| SPLIT, up to 150 Hz | +1.83 / +6.55 | +0.88 / +5.93 | +0.17 / +4.91 | +1.92 / +5.62 | +0.94 / +5.77 | 19.9 % |
| **LONG LOWS, 120 Hz** | −1.57 / +0.81 | −1.10 / +0.57 | −3.95 / −0.09 | +0.18 / +1.19 | −2.64 / +1.68 | **5.1 %** |
| LONG LOWS, 200 Hz | −1.12 / +0.70 | −0.52 / −0.28 | −3.74 / −0.10 | +0.49 / +1.19 | −2.46 / +1.68 | 6.3 % |

- **The peaks are held like the full band.** The true peak is the same or lower, against up to +6.5 dBTP with SPLIT letting the lows through. The overshoot between the samples (up to about +1.7 dBTP) comes from the hard clip itself, as in the full band; SMOOTH ceiling or STITCH after it takes it.
- **A loud low tone comes out about 6× rounder** than fully clipped.
- **The drum loop gets slightly peakier** against its loudness (+0.2 dB): its kick is turned down instead of clipped.
- **The other modes:** CLEAN, MASK and SLAY measured the same way.
- **Why 1 dB under the line.** A held 60 / 100 Hz tone came out with 3.1 / 7.6 % harmonics when the lows were aimed at the line itself, and 2.1 / 3.9 % aimed 1 dB under it, for 0.2 to 0.5 dB less loudness.

## Website
- PEAKSLAYER's page and manual cover LONG LOWS and SPLIT. The clip band bar in the pictures shows the new switch.

## How it was checked
- **Sample by sample against 1.2.2:** identical at the default clip band and in SPLIT, as listed above.
- **pluginval** at strictness 10, three seeds: SUCCESS.
- **tools/stress (ASan):** 29 of 29 ok.
- **Phase, pre-ringing and principles** at the defaults and with LONG LOWS at 120 Hz: no change from 1.2.2. With the input pushed 6 dB, nothing comes before a hit; the look-ahead gain only turns sound down, it adds none.

Not checked: any of this in a DAW, or run on Windows or a Mac. Everything was measured, not listened to.

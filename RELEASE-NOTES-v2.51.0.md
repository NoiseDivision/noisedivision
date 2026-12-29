# Noise Division v2.51.0

## New: WAVER 1.0.0, modulation that stays solid
- **Five effects:** CHORUS (1 to 8 voices), HYPER / DIM, FLANGER, PHASER (VINTAGE, SMOOTH, DEEP, SPIRAL, CLASSIC) and TREM / PAN, plus a **second effect** after the first.
- **Guards:** LOW GUARD keeps the lows dry and centred, MONO GUARD holds the width where the mono sum would lose too much, DUCK ON HITS steps the effect back on drums, and PEAK GUARD keeps the peaks at the input's.
- **RATE with a BPM switch** in the knob's corner: free in Hz, or locked to the song from 1/16 to 4 bars.
- A live view of the notches or voices over the spectrum, 20 Hz to 20 kHz. 28 presets. Zero latency.

## New: T-MINUS 1.0.0, launch control for build-ups
- **One fader, THRUST:** automate it towards a drop and the filter climbs, the beat rolls, a riser comes up, the space opens and the track gets wider.
- **Drop markers** set at the DAW's cursor, each with BUILD, EXIT or FALL, a HOLD before the drop and CUT, WASH or CARRY at zero. CUT gives back the dry track exactly from the marker's sample.
- **Silent on stop:** when the DAW stops, T-MINUS fades out in 10 ms and goes quiet, with nothing left ringing when play starts again.
- PEAK GUARD and LOW GUARD. 19 presets. Zero latency.

## Website
- WAVER's and T-MINUS's pages and manuals, in a new **Movement** group on the home page, after ALLIGATER in the plugin order.

## Checks (WAVER and T-MINUS)
- The plugin tests (T-MINUS's include the stop and restart checks): all OK. pluginval, strictness 10, seeds 0x1a2b, 0x66406dd and 0x7f00: SUCCESS for both.
- The stress tests under AddressSanitizer (NaN and infinity in, odd blocks, bypass, sample rates, mono, fuzzing, huge blocks, latency, transport jumps, the window, threads): 29 ok, no findings, for each.
- Linux only: not run in a DAW or built on Windows or macOS here. Measured, not listened to.

# Noise Division v2.50.0

## New: ALLIGATER 1.0.0, an LFO tool and rhythm shaper
- **Six lanes** of drawn curves on one timeline: GATE, DUCK, FILTER, TIME (repeats and slow-downs to a tape stop), WIDTH and CRUSH. Each lane has SMOOTH and MIX.
- **The sound behind the curve:** the editor draws the music along the lane, what goes in in grey and what comes out in the lane's colour.
- **Lane tiles** above the editor (each with its curve, playhead and average) and a row of 16 **quick shapes** under it, one click each.
- **BANDS:** every lane but TIME on the lows, mids and highs apart, the splits dragged over a live spectrum of what goes in and comes out.
- **Four patterns**, switched by MIDI notes C1 to D#1 and chained bar by bar; the lanes play from the song, restart on MIDI notes, or restart on the sound's own note starts.
- **FOLLOW THE NOTES, GHOST, VARIATION**, a sidechain for DUCK, MIDI OUT (a lane as a CC), a level guard and a click guard. 36 presets in 16 styles. Zero latency.
- **Editing:** click to add a point, double-click to delete one (the first stays), right-click a point to type its value or set its segment type, drag a segment's diamond to bend it.

## Website
- ALLIGATER's page and manual, in a new **Rhythm** group on the home page and after CHAINR in the plugin order.
- The presets heading now counts the presets, not the groups they are listed in: TARE 16, RECALL 61, SPOTLIGHT 44, TARNISH 34, BRUNT 26 and QUENCH 17 (they read 5 to 12 before).

## Checks (ALLIGATER)
- The plugin test, 65 checks including clicks on every button, the lane tiles, the quick shapes, the band view and double-click delete: all OK. pluginval, strictness 10, seeds 0x1a2b, 0x66406dd and 0x7f00: SUCCESS.
- The stress tests under AddressSanitizer (NaN and infinity in, odd blocks, bypass, sample rates, mono, fuzzing, huge blocks, latency, transport jumps, the window, threads): 29 ok, no findings. No pre-ringing.
- **A bug found and fixed on the way:** with FOLLOW THE NOTES on, after a gate step had waited for its note the lane could read the next moment as a wrap and jump back to the start of its curve, and the waits could add up past REACH. A step now waits at most REACH behind the grid.
- **Optimised:** the lanes' parameters are looked up once instead of building their names as text on the audio thread every block, and the block's coefficients are kept between blocks. With every lane in three bands, extras on and 32-sample blocks: 4.1 % of a core before, 3.4 % after at 48 kHz; 10.0 % before, 5.7 % after at 96 kHz. With 512-sample blocks: 2.9 % at 48 kHz. Memory: 3.7 MB per instance at 48 kHz.
- Linux only: not run in a DAW or built on Windows or macOS here. Measured, not listened to.

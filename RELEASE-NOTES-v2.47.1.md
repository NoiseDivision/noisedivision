# Noise Division v2.47.1

## RECALL 1.0.1
- **Fixed: bent, late echoes at the start of playback.** When RECALL is prepared, it sets its delay time from its own default tempo (120 BPM). The host's tempo arrives with the first block of audio. If sound came in right away, RECALL glided from the default delay time to the right one under the first notes, like a tape speeding up. The first echoes came out bent and off the beat, as if a tail from somewhere else were carrying over.
  - Measured on the keys demo at 174 BPM: for the first 1.5 s the echoes sat near 490 ms instead of 345 ms.
  - Now a delay that holds nothing (just prepared, or after a silence) takes its delay time at once, before the first sound goes in. On the same demo the echoes are 345 ms from the first note.
  - A time change while echoes are still ringing glides as before (that is the tape sound).

## Website
- **AZIMOTH:** a TREE demo: the drum kit in a room, the TREE AMOUNT slider from 0 to 100 %.
- **RECALL:** all four demos rendered again with 1.0.1. The keys demo now starts at the clip's first clean note (the clip began inside a note left over from before its cut).
- **PEAKSLAYER:** a CLIP BAND section on the page (short tops, long lows), and a Long lows demo with three buttons: Before, Without LL, With LL. The demo is pushed too hard on purpose, so the difference is easy to hear.

## How it was checked
- RECALL's engine tests (CharTest, EngineFuzz: 10080 blocks at six sample rates, all finite) and PluginTest: ALL OK.
- pluginval at strictness 10, three seeds: SUCCESS.
- The keys demo's echoes measured against the input in half-second windows from the start: 345 ms in every window (before the fix, 212 to 489 ms in the first 1.5 s).

Not checked: any of this in a DAW, or run on Windows or a Mac. Everything was measured, not listened to.

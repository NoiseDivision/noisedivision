# Noise Division v2.30.0

## HAZMAT 1.1.0: PUNCH fattens the low end
PUNCH is now a low-end fattener, in the spirit of Sausage Fattener's FATNESS but kept to the lows. PUNCH at 100 % is about the Fattener at 50 %.
- The kick's body and tail are held up to the hit's own peak and saturated. That gives a longer, heavier low end with new low harmonics, while the peak itself barely moves.
- It follows each hit's level, so it behaves the same on quiet and loud drums. It fades out far below the hits, so the noise between them isn't lifted.
- BUS mode: the kick's band gets the full amount and the snare's band a lighter share, each by BALANCE (ghost notes by GHOST PUNCH). The top band is never touched, so the hats and the crack stay clean.
- Drum modes: it works up to about 2.5 × BODY Hz.
- Fixes the old PUNCH thinning out the low end. It spiked the first few milliseconds of each hit into the clipper, so the body sounded smaller next to it.
- The knob reads 0–100 %. Old sessions, automation and presets still load: 6 dB becomes 50 %. Presets that used PUNCH now sound fatter rather than snappier.
- The readout under the screen is now FAT: the biggest lift right now.

## SHEAR 1.1.0: EQ, OTT glue and a REJECT filter
- **EQ**: the new EQ button next to SLICES opens a four-point EQ over the display (low shelf, two bells, high shelf, ±18 dB each).
  - PRE pushes what goes into the distortion, and the dry sound stays as it is. POST shapes the result, before GLUE.
  - Drag a point, use the wheel on a bell for its width, double-click a point for 0 dB.
  - Every gain and frequency can be moved by the LFOs.
- **GLUE: BUS or OTT**: OTT splits the sound into three bands and in each one pulls the loud parts down and lifts the quiet parts up, by up to +24 dB, never the silence. GLUE sets how deep it goes. BUS is the compressor from 1.0.
- **REJECT filter** (CLASSIC group): a band cut out with a resonant peak on each edge, the Serum kind. MORPH spreads the peaks apart (0.2–4 octaves), and RES makes them higher (up to about +18 dB).
- 4 new presets: BASS · OTT GRIT, DRUMS · OTT SMASH, VOCAL · BITE BOOST, FX · CARVED FUZZ (108 in all).
- The new controls come last in the parameter list, so saved automation keeps its targets.

## Website
- SHEAR and HAZMAT pages, cards and manuals updated for the new controls.
- New SHEAR screenshots: the main image and the gallery now show the EQ button and BUS/OTT.
- HAZMAT's video demo (BUS · SMASH ROOM) re-rendered with the new PUNCH. The source was the demo's own "before" audio, since the original WAV isn't in the repo. To re-render from your WAV: `python tools/render/video/videos.py <clips folder> <vshot bin> hazmat`.
- SHEAR's video demos were not re-rendered: their presets sound the same, and the only visible difference is the EQ button.

## Push order
Unzip after v2.29.4. Plugin changes: push the tag v2.30.0 first, wait for the release build, then push main.

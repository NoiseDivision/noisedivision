# Noise Division v2.20.0

## SNAPLINE 1.2.0 (formerly FLATLINE)
FLATLINE has a new name, and a lot more inside.
- New name: SNAPLINE, with a new logo. Sessions saved with FLATLINE open in SNAPLINE with every setting (it keeps FLATLINE's plugin ID). Some DAWs keep showing the old name until they rescan their plugins.
- Remove FLATLINE before installing SNAPLINE (FLATLINE.vst3, FLATLINE.component and the FLATLINE app). With both installed, the DAW sees two copies of one plugin.
- GLUE: a bus compressor before everything else, with SOLID's Loud, Classic and Subtle sounds and MASTERFUSE's Modern Wide.
- LOW FOCUS: a tighter (or fuller) low end, without phase shift, and PUSH, which lifts the lows only where the limiter has room.
- Six clipper modes: CLEAN (the new default, the most transparent), SOFT, HARD, MASK, and PEAKSLAYER's DRUMS and SLAY. MORE opens the clipper's drawer: DRIVE in 0.01 dB steps, SHAPE, SPLIT, and each mode's own controls. Old sessions keep their mode.
- The CLIP view: what goes into the clipper and where it cuts. Drag a line to set DRIVE.
- The SNAP style: the limiter puts its gain changes where the wave moves fastest, so you hear them least. TIME, SNAP, BITE, SMART and HIGH LAT, with a test view.
- PARTS: set where the song's parts start (in bars or time, or at the DAW's cursor), with a GAIN, a FADE and GLUE / LOW FOCUS / CLIP DRIVE for each part.
- GAIN now comes after GLUE, LOW FOCUS and the CLIPPER, right before the limiter: turning it up adds limiting, never more clipping. Sessions saved with GAIN above 0 sound different (less clipping, more limiting).
- The WAVE and CLIP views fill the whole display.
- The help button's glow is round again (it was cut off at the edges).
- Latency: about 22 ms (LOW FOCUS's split); more with MASK or SNAP. Your DAW compensates.

## PEAKSLAYER 1.1.0
- Four modes: CLEAN (transparent, anti-aliased, 8x linear phase with HQ), DRUMS (the original curve: sessions and presets from 1.0 load here and sound exactly as before), MASK (the distortion kept under what the music masks: HIDE, TILT) and SLAY (an erosion clipper: a grainy crunch in place of aliasing tones: SHRED, TILT, EDGE, STEREO).
- Clip lines on the display: drag them (ALT: one side, for a lopsided clip), type a value, see how deep each peak was cut and how far the clipping sits under the music. View length, FREEZE, the last 10 seconds of peaks, and the knee.
- Transient shapers before and after the clipper (IN SHAPE and OUT SHAPE: TRAN and SUST).
- Oversampling AUTO, 2x, 4x, 8x or 16x, and a HARD or SMOOTH ceiling (SAFE follows it).
- DELTA (hear what's cut) and DITHER (24-bit, 16-bit, 16-bit shaped).
- PARTS: set where the song's parts start, with a GAIN, a FADE, CLIP and the clip band for each part.
- 14 factory presets (CLEAN, MASK and SLAY ones added). The Default preset and a fresh PEAKSLAYER start at CLIP 0.
- A wider window (1000 x 660) and a help button.

## Website
- SNAPLINE page and manual (new pictures, every new feature). The old FLATLINE address takes you to the SNAPLINE page.
- PEAKSLAYER page and manual rewritten for 1.1, with pictures of the interface, SLAY, MASK and PARTS.

## After unzipping into the repo
This release goes on top of v2.19.0 (CHAINR and VITALS). A zip can't delete files, so delete these by hand:
- `plugins/FLATLINE/`
- `docs/img/flatline.webp`, `docs/img/flatline-mask.webp`, `docs/img/og/flatline.jpg`, `docs/img/manual/flatline-*.jpg`
- `docs/manuals/FLATLINE-User-Manual.pdf`

Keep `docs/plugins/flatline/index.html`: it is now the redirect to the SNAPLINE page.

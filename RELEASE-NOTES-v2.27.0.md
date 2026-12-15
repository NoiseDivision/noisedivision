# Noise Division v2.27.0

## SNAPLINE 1.3.0 and PEAKSLAYER 1.2.0: the knobs follow PARTS
- When a part starts playing, the knobs it has its own settings for move there (SNAPLINE: GLUE, LOW FOCUS, CLIP DRIVE; PEAKSLAYER: CLIP, BAND LOW, BAND HIGH). The DAW sees the change, as if you'd turned them.
- Turn one of those knobs while the part plays and the part keeps the new value (its row in PARTS updates). Typing a new value into the playing part's row moves the knob.
- A setting left empty leaves its knob where it is.
- Works with the plugin window closed too.

## TRANSPLANT 1.8.0: SET in SECTIONS
- Each of your sections shows where it starts (time and bar), with a SET button: put the DAW's cursor where the section should start and click SET. The section before it ends there. The first section always starts with the song.
- The cursor's position is shown under the list. If the cursor is past the neighbouring sections, the section starts as near as it can (each section stays at least 2 seconds) and TRANSPLANT says so.
- The SECTIONS drawer is wider to fit this.

## VITALS 1.4.0: STEREO WIDTH
- A new module, STEREO WIDTH (MASTERING PRO): how much of each 1/3 octave is in the sides, as a line across the spectrum, with the reference's line beside yours, the way TRANSPLANT's METERS show it. The session (default) or now. Mono lows shaded under 120 Hz; it tells you whether you're wider or narrower than the reference.
- The REFERENCE layout now has STEREO WIDTH in place of STEREO BANDS.

## Website
- Manuals for all four, with the new texts; a new SECTIONS picture in TRANSPLANT's manual; the VITALS REFERENCE screen shows STEREO WIDTH.

Includes the website changes of v2.26.0 to v2.26.3.

## After unzipping into the repo
Nothing to delete.

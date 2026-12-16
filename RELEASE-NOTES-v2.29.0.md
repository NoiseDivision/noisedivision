# Noise Division v2.29.0 (website only)

## Video demos on the plugin pages
The before/after players on ten plugin pages are now video demos: the plugin's own window plays along with the sound,
and a slider moves through the setting that matters (each clip was bounced through the plugin five times, at the marks
under the slider; between two marks you hear a blend of the nearest passes and see the nearest one). BEFORE greys the
picture out. They start on BEFORE, and B still flips.

- PEAKSLAYER: Drums (CLIP 0–11, Hard Slam), Bass (Slay Bass Grit, BOTTOM −2.5 to −8 dB), Vocal (Soft Glue), Mix (Clean Master, CLIP 0–5)
- HAZMAT (new): Drums, BUS · SMASH ROOM, MIX 0–100 %
- FLASHOVER: Lead (HEAT 0–15 %), Mix (HEAT 0–10 %)
- SHEAR: Drums, Bass (808), Vocal, Mix with their presets, MIX 0–100 %
- SNAPLINE (new): MASK (0–10 dB), SNAP (GAIN 0–9 dB), LOW FOCUS (DENSE 100 to TIGHT 100), GLUE (LOUD, 0–100 %)
- MASTERFUSE: Drums, Bass, Vocal, Mix, AMOUNT 0–100 %
- ALLOY (new): Drums, Bass, Vocal, Mix, Piano with their presets, circuit DRIVE 0–50 %
- SPECTRAKILL: Bass (Upward Detail, UP 0–100 %), Drums, Vocal, Mix (MIX 0–100 %)
- SOLID (new): Drums (DRUM BUS · PUNCH), Mix (MIX · LOUD MASTER BUS), MIX 0–100 %
- BASSYNCER (new): Focus (Glue, CONTRAST 0 to −100 %), Mix (Reese stack, three linked tracks; a still of the window)

The tools that made them are in tools/render/video (vshot.cpp, one renderer per plugin; videos.py, the settings).

No plugin changes: push to main only.

## After unzipping into the repo
These audio files aren't used any more (only CHAINR's player is still an audio player). Delete them:
- docs/audio/peakslayer, docs/audio/masterfuse, docs/audio/spectrakill, docs/audio/shear, docs/audio/flashover,
  docs/audio/krush, docs/audio/dark, docs/audio/shrapnel, docs/audio/pyre, docs/audio/recoil (whole folders)
- docs/audio/before/bass.mp3, drums.mp3, vocal.mp3, mix.mp3, pylead.mp3, pymix.mp3, sh808.mp3
Keep docs/audio/chainr and docs/audio/before/rc*.mp3.

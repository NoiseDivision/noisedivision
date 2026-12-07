# Noise Division v2.18.0

## HAZMAT 1.0.0 (new plugin)
A zero-latency drum bus enhancer.
- PUNCH, CRISP and AIR per drum: in BUS mode the kick, the snare and the hats each get their own detector, and BALANCE sets how much each one gets. KICK, SNARE, HATS and TOMS modes aim the same tools at one drum.
- AIR: a dynamic top-end lift. Quiet tails and dull hits get the most air, already-bright peaks the least.
- KIT MAP: SCAN finds each drum's parts (the kick's body, box and click, the snare's ring and crack, the hats' air...). Drag a part up or down: it only moves while its own drum hits. LISTEN plays only a part's band.
- Per drum LEVEL, ATTACK and SUSTAIN for the kick, snare, rim, ghost notes, hats and toms. Ghost notes and rims are told apart from the snare's accents.
- BOOM: a tuned low ring under the kick, by Hz or by the song's key. GLUE and DARKNESS.
- Parallel COMP and DIST (TAPE, TUBE, FUZZ, CRUSH), side by side or in series, each with its own blend. DIST can be oversampled 2x or 4x.
- Four macros, LEVEL MATCH, DELTA, a clipper (SOFT, HARD, PUNCH) shown on the screen, A / B and 17 presets. Everything starts at zero.
- VST3, AU and a standalone app, Windows and macOS. User manual (PDF) on its page.

## SAUCE 1.0.0 (new plugin)
A mix balancer: every ingredient can be tasted.
- Give each track a ROLE: HERO (must be heard), BODY or BASE. The SAUCE instances in a GROUP hear each other inside the DAW, with no sidechain routing.
- A BODY or BASE makes room for the heroes only in the frequencies where it covers them, and only while it does.
- INGREDIENTS lists every track in the group, its role and how much it is giving way. Solo a hero to hear what it alone takes (with STRAINED).
- Each hero has a WEIGHT and can ask for room in the Mid, the Side or both. STEREO FIELD: STEREO, MID, SIDE, M+S or SMART, with PRESERVE.
- COOK: QUICK (zero latency) or SLOW-COOKED (exact per frequency, with lookahead).
- AUTO SEASON, PLATE MATCH, TASTE SC, MONO CHECK, A / B, UNDO and 24 recipes. Without a role it works as a classic spectral ducker on its sidechain input.
- VST3, AU and a standalone app, Windows and macOS. User manual (PDF) on its page.

## RECOIL 1.2.0
- M/S for the whole bass: BAND's STEREO switches between L/R and M/S. In M/S the middle ducks for the kick and the sides only by SIDES, so a wide bass keeps its width. Works with every trigger.
- RM, improved (the SHAPE panel holds RM's own controls in RM mode):
  - STYLE: HEADROOM (as before) or SHAPE (new: the duck follows the kick's own waveform, at any kick level).
  - DRIVE (SHAPE): right, even the kick's quieter parts squeeze the bass; left, only its peaks.
  - SOFTEN: lookahead smoothing. The squeeze glides into each peak instead of jumping: much less grit, no clicks. Adds 10 ms of latency (reported to the DAW). OFF keeps zero latency.
  - WINDOW: RM only for this long after each kick, so a long 808 tail doesn't keep squeezing the bass.
- New presets: RM Shape, RM Soft Headroom, RM Kick Window, Wide Bass, Mono Kick.

## VITALS 1.2.0
- Nine new strip palettes, 20 in all:
  - BLACKOUT, LAGOON, REEF, ABYSS, AURORA, CANDY and PAPER: made to read on a phone in Shorts, Reels and TikTok, with solid grounds and strong contrast.
  - TOXIC: radioactive lime on black, with a poison-purple accent.
  - HAZARD: warning-tape yellow on black, with safety orange.
- Standalone on Windows: the loudness now matches a meter in your DAW.
  - The Windows volume slider is undone, so the reading no longer drops when the volume is below 100 %. WIN VOLUME switches between UNDONE (the default) and IN READING.
  - Fixed: on a busy computer, audio that arrived late was counted as silence, which pulled the loudness down.
  - The status line shows what else changes the sound before VITALS hears it: an app turned down in the Windows volume mixer (in orange), the captured format, and any dropouts.

## Website
- HAZMAT and SAUCE pages, manuals and download buttons.
- RECOIL page and manual: M/S, RM STYLE, DRIVE, SOFTEN and WINDOW, the new presets.
- VITALS page and manual: the 20 palettes, WIN VOLUME, and a troubleshooting entry for when the standalone reads lower than your DAW.

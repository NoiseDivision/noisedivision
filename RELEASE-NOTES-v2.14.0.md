# Noise Division v2.14.0

## MERGE 1.0.0 (new plugin)
A drum layering instrument: up to 8 drum samples merged into one hit that doesn't fight itself.
- ALIGN: every layer's attack lined up with the LEAD's to a fraction of a sample, polarity picked for you (Ø turns it around).
- CATALYST: each layer's phase turned toward the lead's where they overlap, so the body adds up instead of cancelling. The coherence bar shows raw against reacted.
- Spectral assay: BODY, PUNCH, CRACK and AIR, each owned by one layer, several or all; FOCUS sets how far the others step back. ATTACK and SUSTAIN per band.
- Master shaper (ATTACK, PUMP, SUSTAIN, SPEED) and a 4x oversampled clipper (CEIL, SOFT).
- KEY finds the hit's pitch and tunes it to a note.
- Play it from MIDI (C3 at its own pitch), TEST HIT, EXPORT WAV, or DRAG TO DAW.
- VST3 and AU instrument and a standalone app, Windows and macOS. User manual (PDF) on its page.

## Website
- MERGE page, manual and download buttons; it's first in the plugin list and the signal chain.
- Phones: the Plugins menu now scrolls, so every plugin can be reached.

## Build
- MERGE added to the build and the suites. It's an Audio Unit instrument (aumu): `AU_INSTRUMENTS` in scripts/plugins.sh.

# Noise Division v2.22.0

## BASSYNCER 1.0.0 (new plugin)
Basses as one: layered basses that add up instead of cancelling.
- MIX: each bass gets its own band (SUB, LOW, BODY, the main bass, AIR), measured in multiples of the note and moving with every note. Where two layers meet, the lower one's phase is turned, continuously, so they add up. The main bass is never changed.
- LINK (one instance per bass track, nothing to route) or SC (up to four basses into one instance on its sidechain inputs). Several tracks can share a role: MATCH evens them, BEST lets each keep its strongest harmonics.
- TUNE: each track's spectrum with the note's harmonics numbered, a harmonic EQ that follows the note, free bands and each track's balance in its role.
- EVEN NOTES, FOLLOW (the main bass's movement on the sub), MONO BELOW, GLUE, HANDOVER WAVES with the alignment shown.
- FOCUS: the low end of a mix or master. A region (AUTO below 3 x the note, or MANUAL 20-300 Hz) split off in linear phase: CONTRAST, GAIN, TRANSIENT, SUSTAIN, TIGHTEN, EVEN NOTES, CLEAN MUD, MONO BELOW, GLUE, GAIN MATCH, DELTA, SOLO, SHARP or SOFT edges.
- 18 presets (5 MIX, 13 FOCUS), help pop-ups (the ? key), A/B.
- Pitch from MIDI or tracked from the lowest bass. Latency: MIX 0 (HQ 40 ms), FOCUS 47 ms (HQ 87 ms).
- VST3, AU (a music effect: it takes MIDI) and Standalone, Windows and macOS.

## Website
- BASSYNCER page (with pictures of MIX, LINK, TUNE, SC and FOCUS) and its user manual. It sits in the chain on the home page between DARK and CHAINR; the suite is 18 plugins.

## Build
- scripts/plugins.sh and the workflow build BASSYNCER (code Bsyn, an Audio Unit music effect) and add it to the suite.

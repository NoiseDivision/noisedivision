# BASSYNCER

Basses as one. Layered basses get a band each (SUB, LOW, BODY, the main bass, AIR), measured in multiples of the note
and moving with it; where two layers meet, the lower one's phase is turned, continuously, so they add up instead of
cancelling. The main bass is never changed. FOCUS mode works on the low end of a mix or master instead.

- MIX, LINK (default): one instance on each bass track; set ROLE and GROUP on each, the stack on MAIN.
- MIX, SC: one instance on the main bass, up to four more basses on its sidechain inputs, each with its own role.
- Shared roles (MATCH, BEST), TUNE (per-track harmonic EQ that follows the note, free bands, balance),
  EVEN NOTES, FOLLOW, MONO BELOW, GLUE.
- FOCUS: a region of the low end (AUTO: below 3 x the note; MANUAL: 20-300 Hz) split off in linear phase:
  CONTRAST, GAIN, TRANSIENT, SUSTAIN, TIGHTEN, EVEN NOTES, CLEAN MUD, MONO BELOW, GLUE, GAIN MATCH, DELTA,
  SOLO, SHARP or SOFT edges.
- Pitch from MIDI (any instance of the group) or tracked from the lowest bass. LIVE: no look-ahead; HQ: 40 ms.
- Latency: MIX 0 (HQ 40 ms); FOCUS 47 ms (HQ 87 ms).

Plugin code `Bsyn`, manufacturer `Nsdv`; an Audio Unit music effect (it takes MIDI). VST3, AU and Standalone.
Presets: Windows %APPDATA%\BASSYNCER\Presets; macOS ~/Library/Application Support/BASSYNCER/Presets.

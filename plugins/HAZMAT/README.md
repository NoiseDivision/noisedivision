# HAZMAT

Drum enhancer by Noise Division: punchier hits, a crisper top end, BOOM, per-drum shaping and a parallel comp + distortion section.
It runs with zero latency (unless you switch on DIST oversampling), so the drums never move in time.

## Sections
- **MODE**
  - **BUS** is for the whole kit. The kit is split in three: kick, snare and hats each get their own hit detector.
  - **KICK / SNARE / HATS / TOMS** are for a single drum.
- **CORE**
  - **PUNCH** fattens the low end, like a Sausage Fattener kept to the lows (100 % here is about 50 % there). The kick's body and tail are held up to its peak and saturated, for weight and low harmonics. The peak itself barely moves. The snare's band gets a lighter share and the top band is never touched, so the highs stay clean. In the drum modes it works up to about 2.5 × BODY Hz. The **FAT** readout under the screen shows the biggest lift.
  - **CRISP** lifts the top of the hits and adds new harmonics up high.
  - **AIR** is a dynamic top-end lift: quiet tails and dull hits get the most air, bright peaks the least.
  - **GLUE** is a gentle bus compressor.
  - **BOOM** adds a tuned low resonator that rings under the kick. Tune it with the **HZ | KEY** switch above the knob: by **HZ** (30–120 Hz), or by the song's **KEY** note (C1 to B2, e.g. E1 = 41 Hz). Switching carries the setting over to the nearest note, or that note's Hz. **DECAY** sets how long it rings (50 ms – 1.5 s).
  - **DARKNESS** tilts the tone: right is darker, left is brighter.
  - **BALANCE** (BUS mode) sets how much KICK, SNARE and HATS each get.
  - **FOCUS** (drum modes) has BODY Hz, CLICK and TAIL.
- **KIT MAP** (the KIT MAP button on the screen opens it as its own page; MAIN goes back)
  - **SCAN** listens to the hits and finds each drum's parts: BODY, BOX, CLICK, RING, CRACK, AIR and so on.
  - Drag a part up or down for its level, and sideways to move it. You can drag it in the lanes or by its marker on the curves. A part only acts while its own drum is hitting.
  - **DRUMS** balances and shapes the kit, per drum and only while that drum hits:
    - **LEVEL** (−12 to +12 dB): the whole hit louder or quieter.
    - **ATTACK** (±12 dB): more or less of the hit's front edge.
    - **SUSTAIN** (±12 dB): more or less of its ring.
    - Drag a cell, or a lane's name for LEVEL. Double-click: 0 dB. Right-click: add it to a macro. In BUS mode each level works in the band where that drum lives. The snare's level also reaches into the top band for its wires.
  - The **PART** panel tunes the selected part:
    - LEVEL, FREQ and WIDTH knobs.
    - **LISTEN** plays only that part's band, so you can find the spot by ear.
    - **RESET** puts the part back to its defaults.
  - The panel bottom right has the SNARE HITS knobs (BUS and SNARE modes) or the drum's FOCUS knobs (KICK, HATS and TOMS modes).
  - In BUS mode, the scan also moves the band splits to where this kit sits.
  - In a drum mode, the scan also sets BODY Hz and CLICK.
- **Snare hits** (in BUS and SNARE modes) are sorted into SNARE (accents), RIM (rimshots and cross-sticks) and GHOST (quiet notes). Each has its own lane in KIT MAP.
  - **GHOSTS** sets the level of the ghost notes.
  - **GHOST PUNCH** sets how much PUNCH the ghost notes get.
  - **GHOST BELOW** sets how far under the accents a note has to be to count as a ghost.
  - **RIM SENSE** sets how easily a hit counts as a rim.
  - The ghost decision takes about 1.5 ms and the rim decision about 4 ms. The very start of each hit is treated as an accent, which keeps everything at zero latency.
- **PARALLEL**
  - **COMP** has THRESH, RATIO, ATTACK and RELEASE.
  - **DIST** has TAPE, TUBE, FUZZ and CRUSH, plus DRIVE and TONE. Its level follows itself.
  - **1× / 2× / 4×** oversamples the distortion (linear-phase), so there's less aliasing at high drive. 2× and 4× add latency (49 / 61 samples at 48 kHz). The host is told, and every other path is delayed to match, so nothing combs. At 1×, HAZMAT has zero latency.
  - **COMP BLEND** and **DIST BLEND** set how much of each is added on top, separately.
  - **ORDER**: SIDE BY SIDE (both fed from the drums, the classic way), COMP > DIST (the distortion gets the compressed drums) or DIST > COMP.
  - **HP / LP** filter the parallel returns.
- **MACROS**
  - There are four macros, all automatable.
  - Right-click any control to add it to a macro.
  - Drag a target row to set its depth. Right-click a row to invert or remove it.
  - Double-click a macro's name to rename it.
- **OUTPUT**
  - **CLIP** at -0.1 dBFS: SOFT, HARD or PUNCH. The screen shows it: red caps on the bars that were clipped (taller = harder), a red light over the OUT meter, and **CLIP** under the screen with how many dB it takes off.
  - **MIX** and **OUTPUT**.
  - **LEVEL MATCH** keeps the input's loudness.
  - **DELTA** plays only what HAZMAT changes.
- **Presets and A/B**
  - Factory and user presets: user presets are saved in `%APPDATA%\HAZMAT\Presets` on Windows and `~/Library/Application Support/HAZMAT/Presets` on macOS.
  - A/B compare.
  - **?** opens the help.

Fonts: Big Shoulders, Archivo Narrow and JetBrains Mono, all under the SIL Open Font License (see Assets/*-OFL.txt).

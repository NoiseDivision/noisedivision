# Noise Division v2.31.0

## New: AZIMOTH 1.0.0, spatial reverb
AZIMOTH puts every track in one shared room. Link the copies on your tracks to the same ROOM and they stand in one space, each in its own place: at an angle around the listener, above or below, near or far.
- **HEADPHONES** (3D ear cues), **SPEAKERS** (clean panning, stereo or surround up to 7.1.4) or **MICS**:
  - six stereo setups: XY, ORTF, NOS, AB, Blumlein and a Decca tree
  - mic types estimated from classic microphones
  - OUTRIGGERS, an AMBIENT pair and a CLOSE spot mic to blend in
- **Real reflections** off walls, floor and ceiling of 11 materials, 13 room shapes, and floor plans you draw yourself. The tail is worked out from the same room.
- **Eleven modes**: ROOM, VINTAGE, CHAMBER, HALL, PLATE, SPRING, GATED, BLOOM, SWELL, REVERSE and IR (your own impulse responses). **CLASSIC** turns it into a true-stereo reverb for sends and buses.
- **Reverb EQ**: how long each frequency rings, plus the reverb's own EQ.
- **Effects and output**: DUCK, GATE, FREEZE, HEAT, a DELAY, a sidechain key, and TAIL locked to the song's bars.
- **Views**: a 3D view, an echogram and six more strip views, and TRACKS to edit every linked track from one window.
- **Presets**: 86, including 14 MICS rooms.
- **Big sessions**: ECO switches the whole room at once. Only the window in use animates at full rate, so many open windows don't swamp the host.
- **CPU** on an i7-12700K, per track: about 2.9 % of a core for a HALL on headphones, 1.1 % with EARLY + ECO and one TAIL bus.

## HAZMAT
- The website demo was re-rendered from the original drum loop. v2.30.0's was made from an MP3 copy.

## Website
- AZIMOTH page with three demos:
  - Vocal: PLATE · VOCAL GOLD, MIX 0–100 %.
  - Drums: MICS · LONDON SCORING ROOM, the kit moved from 0.5 to 10 m.
  - Moth: TEST IT's moth taken all the way round your head.
- The page also has screens, every control, the modes and the presets, plus the user manual (PDF).
- Home page: a new **Space** section for AZIMOTH. The suite now has 16 plugins.
- SHEAR's share image now shows the 1.1 screenshot.
- tools/render/video: AZIMOTH added (`azimoth_vshot`, three demos in videos.py).

## Push order
Unzip after v2.30.1. AZIMOTH is a new plugin in the build: push the tag v2.31.0 first, wait for the release build, then push main.

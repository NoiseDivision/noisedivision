# AZIMOTH 0.7.0

New in 0.7.0
- **MICS** (beside HEADPHONES / SPEAKERS, stereo out, PLACE): the room heard through a stereo mic setup where the listener
  stands, in place of the head. SETUP: XY (cardioids at one spot, 90 degrees), ORTF (17 cm, 110 degrees), NOS (30 cm, 90
  degrees), AB SPACED (omnis), BLUMLEIN (crossed figure-8s, the back lobe in reverse), DECCA TREE (three omnis, the centre
  one forward, fed to both sides). SPACING (AB, DECCA: 0.2-4 m, drag up / down) and HEIGHT (0.5-6 m). Every reflection
  reaches each mic along its own path, through its pattern; the tail follows the pattern (cardioids hear about a third of
  it, so they sound drier) and the pair (coincident: narrower). Drag and turn the setup on the stage like the head. The
  setup, spacing, height and the HEADPHONES / SPEAKERS / MICS choice are shared by the linked tracks.
- **MIC TYPE** (beside SETUP): IDEAL (the pattern exactly, flat) or ESTIMATES of classic models from their published curves:
  LARGE TUBE (U47 / U48 type), LARGE SMOOTH (U67 / C12 type), SMALL CONDENSER (KM84 type), OMNI SPHERE (M50 type), RIBBON,
  DYNAMIC (SM57 / 421 type). Each sets its tone on axis, how its pattern changes from lows to highs (per band, on the direct
  sound, every reflection and the tail), proximity effect up close and, for the tube types, gentle even harmonics on the
  direct sound. Not captures of real mics (MANUAL-NOTES.md has the wording for the manual). The MICS presets pick their type.
- **The strip's views**: hover the strip and arrows appear on its sides to step through seven views; right-click opens a drawer
  with all seven. TAIL (as before); ECHOGRAM (this track's direct sound and each reflection as it arrives, first bounces
  coloured by their surface's material, the tail building after them, PRE-DELAY and the 50 / 80 ms clarity marks, and the
  strongest first bounce in words; from the room model, no audio); DECAY (how long the lows, mids and highs ring); LOAD
  (every linked track feeding the room over the last 8 s, with its share); MASKING (band by band over time, red where the
  reverb is as loud as the dry sound or louder); STEREO (the reverb's goniometer, correlation and width); DELAY (the echoes as the delay's settings make them: left up,
  right down, fading with FEEDBACK, on the song's beat grid, with DUCK's live gain reduction; off: "Delay is off"). The view is saved
  with the session. In CLASSIC the strip is a drawer: the VIEWS tab under the reverb's shape slides it up over the shape.
- **3D** (beside EDIT): the stage in perspective, as a wireframe with the walls facing the camera cut away. Tracks stand on
  stems showing their height, this track keeps its moth, the head or the mic setup (with the same pencil-and-lobe icons,
  outriggers and ambient pair) hangs at its real height. Drag to orbit, drag the moth to move this track across the room at
  its height, shift-drag for its height, scroll to zoom, double-click to reset the camera. The head is a shaded ball (ears and
  nose turn with it); each mic is a pencil pointing along its real aim over its pickup pattern lying level at its height.
  MATERIALS draws each surface's
  material on it (planks, brick, tile, carpet, panels...) with its name; shaped rooms show each wall piece's own material.
  Plain drawing, no OpenGL; the whole window draws in about 19 ms with materials on (2D: 16 ms). EDIT goes back to 2D.
- **MIC POSITIONS** (a row of faders under the setup): MAIN (the setup), OUTRIGGERS (two omnis 2 m outside the main pair,
  for width), AMBIENT (two cardioids 6 m behind and 2 m up, facing away: mostly room) and CLOSE (each track's own spot mic:
  dry, panned where it sits, arriving before the room's mics). Drag up / down, double-click resets, all the way down is OFF.
  A position that's off isn't worked out (no CPU); its fader moves live. Outriggers and ambient take the 1st and 2nd order
  only, so a Decca tree with both costs about 1.8x the tree alone (this machine: 11 % -> 19 % of a core per track). The tail follows the positions (added as power) and
  opens up as the spaced pairs come in. Shared by the linked tracks. The Decca presets add outriggers and ambience; the
  close-up rooms (GARAGE DRUMS, GUITAR ROOM, BRASS ROOM, VOCAL ROOM) add the spot mic.
- **MICS presets** (new MICS category, 14): rooms built from the published sizes and decay of famous recording spaces,
  each with the setup engineers use there: LONDON SCORING ROOM, LONDON CHURCH HALL (hexagonal), HOLLYWOOD SCORING STAGE
  (Decca trees); LONDON ROCK ROOM, STONE STAIRWELL DRUMS, ECHO CHAMBER (spaced omnis); NEW YORK WOOD ROOM (ORTF), BERLIN
  BALLROOM (Blumlein), STONE CHAPEL (NOS), SMALL LIVE ROOM (XY); and four close-up rooms: GARAGE DRUMS and BRASS ROOM (dynamics),
  GUITAR ROOM (ribbons), VOCAL ROOM (large tubes). Loading one switches to MICS. The names describe the
  rooms rather than naming the studios.
- **Delay DUCK and RELEASE**: the echoes dip (up to 30 dB) while the track plays, following DUCK KEY (this track or the
  sidechain), and come back over RELEASE. Five vocal / groove presets use it, plus a new Normal - Ducked Vocal 1/8D.
- **CPU readout** in the stage header: this copy's share of one core, red above 20 %.
- **AzBench**, a CPU bench to run on the machine you mix on (see below).
- Fixes: the listener can be dragged and turned in PLATE, SPRING and IR too (it was pinned to the middle, so it seemed to
  work only on some presets); the TRACKS drawer opens over TEST IT.

Measuring CPU on your Mac / PC
    cmake -B build -DAZIMOTH_BENCH=ON -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release --target AzBench
    then run build/AzBench_artefacts/Release/AzBench (about 3 minutes; "AzBench quick": under one). It prints a table and
    writes AZIMOTH-bench-<computer>.txt beside itself: % of one core per track and tracks per core for HALL / ROOM, ECO,
    EARLY + a shared TAIL bus, DRY, SPEAKERS, MICS, a shaped room, PLATE, SWELL, CLASSIC, 64 tracks and 7.1.4.
    On this test machine (a slow 2.3 GHz cloud Xeon): HALL 7.6 % of a core per track, ECO 4.9 %, EARLY + one TAIL bus 7.1 %,
    EARLY + ECO + TAIL bus 3.1 %, DRY 1.4 %, MICS ORTF 8.5 %, DECCA 10.2 %, small ROOM 13.5 %, PLATE 1.3 %. The early
    reflections are the cost, not the tail: a shared tail alone saves little; ECO is what helps.

New in 0.6.0
- **The look**: darker and neutral (near-black, no navy), blue for the room and its decay, the moth's own amber (#FFC56B)
  for everything else (the EQ curve, MIX, the track's knobs, whatever is switched on). Both modes.
- **CLASSIC's window**: the room strip on top (mode, surfaces, FREEZE), the reverb's shape (decay + EQ, the big editable view)
  across the whole window, and the knobs underneath: the room's (DECAY big) on the left, this track's (MIX big) on the right.
  No small EQ view and no tail strip in CLASSIC. PLACE / CLASSIC sits in the top bar, next to the logo.
- **PLACE / CLASSIC** (top left of the stage). PLACE is AZIMOTH as before: this track placed in the room. CLASSIC is a
  traditional reverb: the track passes as it is, and its left and right feed a true-stereo reverb (two sources at -30 / +30
  degrees in the room, at the DISTANCE you set). The stage gives way to the big decay / EQ view; Azimuth, Elevation,
  KEEP LEVEL and TRACKS go. Use it as an insert (MIX 20–40 %) or on a send / bus (MIX 100 %). The room, materials, modes,
  presets, EQs and the room link all work the same. A CLASSIC copy doesn't appear on the other tracks' stages.
- **HEADPHONES / SPEAKERS** (PLACE, stereo out). HEADPHONES is the 0.5 sound: each ear gets its own delay and head shadow
  (3D on headphones). SPEAKERS pans the direct sound and every reflection over the two speakers with no ear cues, so
  nothing gets coloured on monitors or folds down oddly to mono.
- **Surround and immersive outputs**: 5.0 / 5.1 / 7.0 / 7.1, 5.x.2, 5.x.4, 7.x.2, 7.x.4, 7.x.6, 9.x.4, 9.x.6 (up to 9.1.6).
  Put AZIMOTH on a surround or Atmos bed track (input mono, stereo or the same layout). The direct sound and each
  reflection are panned over the speakers from the direction they really come from; every speaker gets its own
  uncorrelated tail; the LFE stays silent. Behind, above and to the sides are real places now. Works in PLACE and CLASSIC.
- **SHAPE** (on the stage, top right; in CLASSIC in the room strip): the room's floor plan, shared by linked tracks and
  stored in presets. SHOEBOX (the plain box, as before), FAN (a fan-shaped auditorium), HORSESHOE (an opera house),
  VINEYARD (no two walls parallel), ARENA (an oval), and the odd ones: DOME (a round room, half again as high; its
  ceiling is flat in this version), L-SHAPE (round a corner: a track up the other arm is heard through the room, its
  direct sound ~12 dB down and dull), CROSS (a cruciform church), HALLWAY (long, narrow, low), TUNNEL (a long concrete
  tube; its arch is flat here), STAIRWELL (a small floor, very tall), HEXAGON and PARKING GARAGE (wide, 2.6 m high; no
  pillars). The last five set their own size from the mode's (a HALLWAY in a HALL is a grander hallway).
- **The room editor**: EDIT (on the stage, next to SHAPE; PLACE only, not PLATE / SPRING) turns the stage into the floor
  plan. Drag a corner (1 % steps), double-click a wall for a new corner, right-click a corner to remove it, click a wall
  for its own material (or AS THE ROOM: by the way it faces). Up to 16 corners. A drawing that can't be built (walls
  crossing, the listener outside or squeezed against a wall) isn't taken, and the reason shows under the plan. Editing a
  factory shape copies it into CUSTOM first. The drawing is part of the room: linked tracks follow it, undo steps
  through it, sessions and user presets keep it. DONE (or picking a shape) leaves the editor.
  **Curved walls**: scroll on a wall (up: it bows out, down: in) or drag the small diamond in its middle; double-click the
  diamond to straighten it. Up to half a circle. Bowed out (away from the room) it focuses like a concave mirror (an apse,
  the back of an opera house: hot spots); bowed in it spreads the sound (a convex bay or panel: softer, more diffuse).
  Each curve is built from 6 straight pieces; a room is at most 32 pieces (a 28-piece room's paths take ~13 ms to find).
  A bend that takes the room outside its box, crosses a wall or reaches the listener isn't taken (the reason shows).
  **Factory shapes as curves**: DOME and ARENA are 4 corners with 4 quarter-circle walls, HORSESHOE has its back as two
  curves, FAN has a curved back wall. EDIT on them gives those few corners and diamonds to reshape. A drawing keeps the
  box of the shape it came from (the DOME's round 29 x 29 x 21 m in HALL, a HALLWAY's long narrow one), so pressing EDIT
  doesn't change the sound. Against 0.6's earlier polygons: the same level and decay (within 0.6 dB and 2 %).
- **Fixed**: after a restart (or a new sample rate / layout), the output filters (MONO <, the reverb EQ), the ducker and
  KEEP LEVEL started from where the last run left them: a small bump in the first milliseconds. They start fresh now. The plan is drawn inside
  the mode's box (its size: the mode and SIZE).
- **Mode order on screen**: ROOM, VINTAGE, CHAMBER, HALL, PLATE, SPRING, GATED, BLOOM (the parameter keeps its old values,
  so sessions and automation are unchanged). Walls take the SIDES materials by the way they face.
  Reflections are worked out wall by wall (up to the third bounce, the strongest 110 kept); the room's decay follows its
  volume and surfaces. Twelve presets show them off (SHAPE · ...). Picking a shape takes under 4 ms; a copy runs 9–15x
  real time in HALL (DOME the heaviest). The stage draws the plan to scale and zooms out to show all of it.
- **ROOM / EARLY / DRY** (This track panel, per track): how much of the room this track gets. ROOM: reflections and tail
  (as before). EARLY: the first reflections only: near and far still read, without a wash. DRY: placement only (on
  headphones the ear cues, on speakers the panning) with no room at all; KEEP LEVEL stands aside so distance still changes
  the level. What's off isn't computed: one copy runs ~15x real time on ROOM, ~24x on EARLY, ~90x on DRY. Linked tracks
  share the room; each picks its own amount. Switching while playing fades over 20 ms, and a tail coming back starts from
  silence. In CLASSIC, DRY bypasses the reverb (the track passes as it is, whatever MIX says).
- **FREEZE** (PLACE: the small pill in the output panel; CLASSIC: the room strip): the tail holds as it is and takes in nothing new; let go and it dies away. Holds fully in
  ROOM, CHAMBER, HALL, GATED, BLOOM, VINTAGE; PLATE and SPRING ring very long but slowly fade.
- **MOD** (the room's 5th knob): a moving, chorus-like tail (deeper and faster wobble of the tail's lines). Shared by the
  room and stored in presets (ROOM · SUBTLE CHORUS 45 %, VOCAL · RICH SPACE 25 %).
- **DUCK from the sidechain**: the small **SC** pill above DUCK. Route another track (a vocal, a kick) to AZIMOTH's
  sidechain input and the reverb dips while that plays.
- **UNDO / REDO** (top bar, the two arrows). Every click starts a new step. A / B switching clears the history.
- **Preset browser**: the preset name opens it. Type to search (name, description, tags), filter by tag (the category,
  DRUMS, VOCAL, PIANO, STRINGS, SYNTH, BRASS, BRIGHT, DARK, WARM, SMALL, LARGE, EARLY, MOVING, USER) or by your favourites
  (the star). Click loads and keeps the browser open to audition; double-click loads and closes. SAVE AS..., DELETE.
- **Formats**: VST3, AU, AAX, CLAP, Standalone. AAX needs nothing extra (JUCE 8 carries the AAX SDK) and builds on Mac and
  Windows. To run in a retail Pro Tools it must be signed with PACE's wraptool (Avid developer account, free); unsigned it
  runs in Pro Tools Developer. CLAP comes from clap-juce-extensions (fetched by CMake; `-DAZIMOTH_CLAP=OFF` leaves it out).
- **AUTO GATE** (GATE and CLOSE in the output knobs): the reverb is cut when the track (or the sidechain, with SC) drops below
  GATE's threshold, after a 60 ms hold, falling over CLOSE (20 ms to 2 s). OFF at the bottom. Works in every mode.
- **IR mode** (the last mode pill): load a WAV, AIFF or FLAC impulse response (mono or stereo, up to 30 s; the button where
  the materials were). The room is that file: PRE-DELAY, LENGTH (DECAY: cuts it, with a fade; AUTO = the whole file), the
  reverb EQ, LEVEL, WIDTH, HEAT, DUCK and GATE apply; in PLACE the direct sound is still placed. The file follows the room
  to linked tracks and is kept with the session and in user presets (by its path: a moved file shows MISSING).
- **SWELL and REVERSE modes**: the room's own sound (its materials, size, shape and, in PLACE, where the track is) with its
  decay evened out and a rising envelope over LENGTH (the DECAY knob, 0.1 to 2 s). SWELL rises after each hit and stops,
  like the old Lexicon reverse programs (no latency). REVERSE rises into the hit: AZIMOTH reports LENGTH as latency and
  delays the dry and direct sound by it, so the swell ends on the note (the host lines the track up).
- **LISTENER**: drag the head on the stage to move the listener (the mic) anywhere in the room; scroll on it to turn it
  (5 degrees a notch); double-click it for the usual spot. The tracks stay where they are in the room: their knobs are
  measured from the stage's centre. Shared by linked tracks; not part of presets.
- **DELAY** (the DELAY pill in the output panel swaps the knobs for it): NORMAL or PING-PONG on the track's way out; L / R
  times in ms or notes (SYNC, 1/64 to 1/1, dotted and triplet), LINK, FEEDBACK, a band-pass on every repeat (FREQ, Q),
  DRIVE (tape-like, for dub), MIX (the dry stays full to 50 %). 20 presets of its own: Normal, Ping-Pong and Dub.
- **TEST IT** (on the stage, PLACE): a moth flutters through this track's placement only (no room, no delay), looping,
  in place of the track; drag it round the head to hear where it is. STOP, or closing the window, ends it.
- **Bug fixed: the editor froze with presets full of EQ bands** (your FL Studio report). The EQ view's row of band chips
  flipped between long and short names for ever, so the UI thread never rested: the stage and AZIMUTH stopped answering,
  and FL Studio could fall over when the window was closed and opened again. It now decides once from the full names' width.
  Checked: 40 rounds of CLASSIC, a preset, PLACE, moving the track, closing and reopening the window, with audio on its own
  thread, under AddressSanitizer (no memory errors).
- **Bug fixed: a jump to the opposite side stuck.** Moving a track straight across (-90 to +90, front to back) in one step,
  by automation, A / B or a preset, left it where it was. It now swings round.
- **PRE-DELAY SYNC**: the small SYNC pill above PRE-DELAY sets it as a note at the song's tempo (1/64 to 1/2, D dotted,
  T triplet). PRE-DELAY now goes to 500 ms (synced notes too). Shared by linked tracks, stored in presets.
- **MIX lock**: a preset is the room only, so loading one never touches MIX, OUTPUT, DUCK, SEND or where the track sits
  (now checked by a test, for all presets and user presets).
- **PLATE starts sooner**: about 11 ms after the input instead of 20 (Pro-R's plates: 6 to 12 ms). The four plate presets'
  pre-delays were re-measured so each starts with its Pro-R original.
- **ECO** (top left in PLACE, beside SC in CLASSIC): reflections up to the 2nd order (a shaped room: its best 44) instead of
  the 3rd. One track: PLACE 13 -> 23 times real time (42% less CPU), CLASSIC 10 -> 19 (46%), EARLY 17 -> 39 (56%). The
  reflections lose 0 to 2 dB in some octaves; with the tail and direct sound the difference is about 0.1 dB.
- **TAIL** (a 4th choice after ROOM / EARLY / DRY): only the room's tail comes out (no direct sound, no reflections). For big
  sessions: tracks on EARLY (+ ECO), and one AZIMOTH on a send set to TAIL in the same ROOM, so the tail runs once instead
  of on every track. EARLY + TAIL of the same track adds up to ROOM exactly (difference 145 dB down).
- **Preset browser**: PREV / NEXT step through the category picked in the browser (kept with the session; the arrows'
  tooltips say which). New size tags from each preset's measured decay at 1 kHz: SMALL (under 0.8 s, 27 presets), MEDIUM
  (to 1.8 s, 20), LARGE (to 4 s, 16), VERY LARGE (10). User presets get theirs when saved. A SHAPE tag too.
- **PRE-DELAY fixed**: it only held back the late tail, never the early reflections, so turning it did almost nothing
  (the room always started within 5–20 ms). It now holds back the whole room, reflections and tail, but not the direct
  sound, in CLASSIC and PLACE: 0 / 50 / 250 ms move the reverb by exactly that much.
- **LEVEL** (the room's 6th knob in PLACE, after DIFFUSION in CLASSIC): the reverb's own level, -24 to +12 dB, shared by
  linked tracks and stored in presets. The direct and dry sound don't move. Presets set it so they come in at the loudness
  of the Pro-R preset they were matched to, so switching presets no longer jumps by up to 15 dB.
- **60 Pro-R-matched presets** (29 new): the 31 from before, 13 AMBIENCE presets (KICK, SNARE, CLAP, OPEN HAT, CLOSED HAT,
  FAT, DEEP, LIVELY, SLAPBACK, BRIGHT WIDE EXCITER, GUITAR FAT / RICH / WIDE) and 16 more: ROOM · KICK EXTENSION, DUBSTEP
  SNARE, LARGE PIANO; STUDIO · ACOUSTIC GUITAR, BASS ROOM, WOODEN; HALL · BALLAD SNARE, 80S CINEMA, CINEMATIC SPACE, SOFT
  PADS & KEYS; VOCAL · POWER SLAPBACK, SLAP; AMBIENCE · DRUM SLAP, DRUM ECHO GROOVE, 8TH NOTE FILLER, HAT SHUFFLE. New
  browser tags: AMBIENCE and GUITAR.
  Each was matched against your Pro-R render (your dry drums or vocal through it) at MIX 100 % (the renders are fully wet),
  with the pre-delay measured so the reverb starts when Pro-R's does; size, decay, diffusion, width, low / high cut, a low
  and a high decay band, four reverb-EQ bands and the level were then tuned so the spectrum over time and the width line
  up. Mismatch (average dB over 1/3 octaves, 63 Hz–12.7 kHz, plus width): 5.3–9.4 dB for 59 of 60 (before: 6–24 dB);
  ROOM · SMALL BRIGHT stays the weakest at 12.0. A preset played on its own gives the fitted result within 0.1 dB.
  Known limits: AZIMOTH's PLATE starts about 20 ms after the input, Pro-R's plates at 6–12 ms, so the four plates start a
  little late; AMBIENCE · HAT SHUFFLE needs 255 ms and gets the 250 ms maximum; the moving presets (SUBTLE CHORUS, RICH
  SPACE, WARM VINTAGE, HAT SHUFFLE, VOCAL · SLAP) match tone, length and timing, but the movement itself only roughly.

Test tools in AzHost besides the checks: AZ_SIZES=1 re-measures each preset's decay (Presets.h rt), AZ_LIFECYCLE=1 opens
and closes the editor 40 times through CLASSIC, a preset and PLACE with audio on its own thread (run under AddressSanitizer
here: clean).
Tested here (118 checks, all pass): CLASSIC at MIX 0 is bit-for-bit the dry track and at MIX 100 about as loud as it, and a
left-only click comes back louder on the left (true stereo); SPEAKERS gives identical left / right signals (correlation
1.000, HEADPHONES 0.00); on 7.1.4 a track at +130 degrees is loudest on the right rear surround, the LFE is silent and all 11
speakers carry the tail; CLASSIC on 9.1.6 renders 16 channels; FREEZE holds within 0.4 dB over 5 s and ignores a new burst;
MOD changes the tail and it still ends; sidechain DUCK dips 18 dB; undo / redo; the preset browser's search and tags; the
built VST3 loads in a host, takes 7.1.4 plus the sidechain and opens its window. New in 0.6: the AUTO GATE closes the tail
(-97 dB against -31 dB with it off); an IR plays, follows PRE-DELAY and trims to LENGTH and is shared by linked tracks;
SWELL / REVERSE report their latency, keep the dry track in time and start without a click; turning the LISTENER 180
degrees swaps the sides; TEST IT plays the moth through the placement only and is silent after STOP; the DELAY lands on
time, ping-pong alternates and the worst case stays finite. New in 0.7: delay DUCK holds the echoes 30 dB down under the
track and lets them back after it; MICS at +60 degrees: every setup louder on the right (XY -9 dB with no time difference,
ORTF -12 dB, NOS -9 dB, BLUMLEIN -11 dB, AB 2 m 5.0 ms later on the left), a DECCA TREE centred for a source in front,
cardioids 5 dB less tail than omnis, all finite; the 14 MICS presets switch to their setup and type and play; MIC TYPE: OMNI SPHERE +3 dB
of highs on the direct sound but only +1 dB in its tail, RIBBON -5 dB of highs, DYNAMIC thinner lows, LARGE TUBE about +2 dB
of lows at 0.5 m (IDEAL none), all seven finite; MIC POSITIONS: OUTRIGGERS take XY's left / right correlation from 0.22 to
-0.04, AMBIENT alone is 32 dB less direct against the room than MAIN, CLOSE arrives 15 ms before a Decca tree and sits
right for a track at +60, everything off is silent, all four on stay finite; in PLATE the listener
turned round swaps the sides; the CPU readout reads.
Speed, one copy, HALL, 48 kHz (this machine): PLACE headphones 16x real time, speakers 17x, CLASSIC 11x, PLACE 7.1.4 10x,
CLASSIC 7.1.4 6x.
Not tested here: AU and AAX (they need a Mac / Windows build), Steinberg's VST3 validator and the CLAP validator.
Note: 0.7.0 adds micSetup, micType, micSpace, micHeight, micMain, micOut, micAmb, micClose, dlyDuck, dlyDuckRel and MICS as a third RENDER choice (render is now shared
by linked tracks). 0.6.0 added parameters (place, render, freeze, mod, duckKey, roomUse, shape, rlevel, preSync, preNote, eco, gate, gateRel, lisX, lisY, lisTurn and the delay's dly...); 0.5 sessions load with their old sound (PLACE,
HEADPHONES, MOD 0, LEVEL 0 dB), except that a PRE-DELAY above 0 now really delays the room.

## 0.5.0

New in 0.5.0
- PRESETS (top bar): 32 factory rooms (rooms, studios, halls, churches, plates, vocal spaces, vintage), modelled on the
  Pro-R presets you sent; < > steps through them, the name opens the menu, SAVE stores your own (USER). A preset is the ROOM
  only (mode, size, decay, pre-delay, materials, brightness, diffusion, width, both EQs): where each track sits, its send,
  MIX and DUCK stay. On linked tracks, the whole band's room changes.
- Distance starts at 0.5 m.
- KEEP LEVEL (This track panel, on by default): the track stays as loud wherever you place it; far away sounds far through
  the room instead of quieter. Off: the natural drop with distance.
- The stage's UP/DOWN strip follows the track you're editing (blue when it's another linked track), and the readout above
  the stage shows that track's position.
- MIX is big and in the middle of the output row.

# AZIMOTH 0.4.0 — the night UI

The window (1280 x 820, drag the corner to scale 75–150 %):
- **Top bar**: ROOM link (ROOM 1–8 / OFF) and how many tracks share it, A / B to compare two settings, ? for a help sheet.
- **The stage** (seen from above): drag the moth to place this track; the strip on the right sets its height. Blue lights are
  the other tracks in the same room: drag one to move it, click one to edit it here. Scroll (or pinch) to zoom; double-click
  an empty spot for auto zoom.
- **TRACKS** (stage header): a drawer listing every linked track (name, position, send, level). Click one to edit it: the
  top-right panel turns blue and shows EDITING · its name; BACK TO THIS TRACK returns.
- **This track**: Azimuth, Elevation, Distance, Send (how much goes into the room).
- **Room** (shared): mode, Walls / Floor / Ceiling materials, SIDES (a material per wall), the big DECAY (AUTO = from the
  materials) with Size, Pre-delay, Brightness and Diffusion round it (Twang on SPRING, Era on VINTAGE).
- **Reverb EQ**: the small EQ view; click it or OPEN EQ VIEW for the big one (CLOSE, Esc or a click outside closes it).
  Dots: up to 6 blue (decay) and 8 amber (EQ). Double-click an empty spot to add one on the nearer line, or use + below the
  view; double-click a dot or press Delete to remove it; right-click for its type (low shelf, bell, high shelf).
- **Tail over the dry sound**: the last 4 s: dry outline, reverb in blue, amber where DUCK pulled the reverb down.
- **Output**: Duck (this track), Heat, Tail (decay locked to 1/4–4 bars of the song's tempo), Mono < (reverb lows in mono),
  Width (all shared), Mix, Output (this track).

New in the engine: DUCK, HEAT, TAIL sync, MONO <, DIFFUSION, BRIGHTNESS (tilts the decay and the EQ: brighter rings longer
up top and sounds brighter), EQ band pools. Note: 0.4.0 renames the EQ parameters, so sessions saved with 0.3.0 load their EQ at defaults. Fonts: Chakra Petch and Montserrat (SIL Open Font License,
licences in Assets/fonts) are built into the plugin.

## The EQ view
- Blue line: how long the room rings at each frequency (left axis, seconds). The materials shape it; the three blue nodes
  (DECAY LOW / MID / HIGH) stretch or shorten it, x0.25 .. x4. Not in PLATE / SPRING (no room tail there).
- Amber line: the REVERB EQ (right axis, dB): LOW CUT, LOW shelf, MID bell, HIGH shelf, HIGH CUT. It shapes the reverb only, never the dry sound.
- Behind them: grey = this track coming in, amber traces = the reverb going out (its last frames fade behind it).
- Drag a node: sideways = frequency, up/down = amount. Mouse wheel on a MID node = its width (Q). Double-click = default.
- Both EQs belong to the room: on linked tracks they follow each other like the other room settings.

## Build it with the suite
Copy this folder to `plugins/AZIMOTH`, then (only when you want it in a release):
- `scripts/plugins.sh`: add `AZIMOTH:AZIMOTH:Azmt` to `PLUGINS`
- `.github/workflows/build.yml`: add `AZIMOTH` to the `plugin:` matrix

Local test host (Linux/macOS): `cmake -B build -DAZIMOTH_TESTS=ON && cmake --build build --target AzHost && build/AzHost_artefacts/Release/AzHost /tmp/azout`

## Try the room link in a DAW
1. Put AZIMOTH on 3–4 tracks (drums, bass, vocal…), as an insert. Every copy starts in **Room link: ROOM 1**.
2. On any one track, change **Mode**, **Walls**, **Decay**, **Size**… — the other tracks follow within ~1/30 s.
3. Place each track with **Azimuth** (−180…180, + is right), **Elevation**, **Distance**. These stay per track.
4. **Room** sets how much of that track goes into the room (its "send"); **Mix** blends with the dry track.
5. Put one track on ROOM 2: it gets its own space. Set **Room link: OFF** to unlink a track.
6. A track that joins a room already in use takes that room's settings (so loading a session doesn't overwrite it).

Linking works between copies running in the same DAW process (as with BASSYNCER). Hosts that run each plugin in its own
sandbox process (Bitwig's per-plugin hosting, some Reaper settings) won't share the room.

## Parameters
Per track: Azimuth, Elevation, Distance, Room (send, dB), Mix, Output, Room link (OFF / ROOM 1–8), Mode of use (PLACE /
CLASSIC), Listen on (HEADPHONES / SPEAKERS), Room use (ROOM / EARLY / DRY), Keep level, Freeze, Duck key (THIS TRACK / SIDECHAIN)
Shared by the room: Mode (ROOM, CHAMBER, HALL, PLATE, SPRING, GATED, BLOOM, VINTAGE), Size, Decay (0 = from the materials),
Pre-delay, Walls, Floor, Ceiling, Left/Right/Back/Front wall (AS WALLS or a material), Era ('78 '84 '92, VINTAGE),
Twang (SPRING), Width, Modulation,
Decay low/mid/high (freq, x), Decay mid Q, Low cut, EQ low/mid/high (freq, dB), EQ mid Q, High cut

# Noise Division v2.36.0

Two new plugins: QUENCH, a track compressor that sets itself, and BRUNT, a transient shaper you draw.

## QUENCH 1.0.0 (new)
- **Pick the job, turn one knob.** Five jobs: LEVEL evens out a performance, PUNCH makes hits hit harder, TAME catches peaks, UP FRONT makes it dense and close, GLUE holds a group together. AMOUNT sets how much.
- **It sets itself.** QUENCH measures the track's level, how fast its hits rise and how far apart they come, and works out the threshold, ratio, attack, release, knee and make-up. LOCK freezes them.
- **Three characters**: CLEAN, WARM and GRIT.
- **The whole compressor under MORE**: ten settings, each on AUTO until you move it, with look-ahead to 20 ms, RANGE, HOLD and MIX. A filter on what it listens to, EXT IN, LISTEN, stereo LINK.
- **BEAT**: the song's beat ducks the track, with no kick to route.
- QUALITY 2x, 4x and 8x, a SAFE ceiling, DELTA, A / B, undo, hover help, 17 presets with arrows to step through them.
- Latency: zero in four of the five jobs; TAME looks 1 ms ahead. AHEAD and QUALITY add theirs, reported to the DAW.

## BRUNT 1.0.0 (new)
- **Draw the hit you want.** The screen shows one hit, 300 ms long, grey before and yellow after. A line of dots says how many dB louder or quieter the sound is at each moment after a hit starts.
- **One line or two.** SPLIT off (the default): one line for the whole sound. SPLIT on: one for the low end and one for the top. The sound is never cut into bands: the two lines are moving shelves, so with nothing drawn the output is the input, sample for sample.
- **FROZEN or LIVE**, the last 48 hits to step through, and their AVERAGE.
- **ALL, LOUD or QUIET** hits; hits found in the whole sound, the lows, the highs or a sidechain.
- **PUNCH and AIR** from HAZMAT, **CLIP-SAFE** under a CEILING, MATCH, DELTA, A / B, undo.
- A light and a dark look, 26 presets with arrows to step through them.
- Latency: 2 ms with AHEAD on, zero with it off.

## Website
- Pages, manuals (12 pages each) and share images for QUENCH and BRUNT; both are on the home page and in the suite download.
- **Fixed: the download buttons on the SPOTLIGHT and TARNISH pages.** Both plugins were missing from the list the buttons read, so the buttons showed "The downloads aren't up yet" instead of starting the download.

## How it was checked
- QUENCH: 66 measured checks; BRUNT: 49. Both also with a memory checker, and 29 of 29 in tools/stress with no findings. Figures in each plugin's TESTING.md.
- Both built as VST3 and standalone on Linux. A local Windows build of each has had a first listen.
- The new pages were opened in a browser at desktop and phone width: no errors, no sideways scroll, and the download buttons point at the release files.

Not checked: macOS and the AU (the release build is the first), and tuning by ear. QUENCH's jobs and BRUNT's presets are set from measurements, not from listening.
There are no audio or video demos for the two plugins yet.

## Push order
This package also contains v2.35.0 (MERGE 1.1.0): unzip after v2.34.1 or after v2.35.0. New plugins: push the tag v2.36.0 first, wait for the release build, then push main.

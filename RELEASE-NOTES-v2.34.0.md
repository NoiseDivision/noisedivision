# Noise Division v2.34.0

Two new plugins, both behind one knob, and a section for the one-knob plugins on the home page.

## New: SPOTLIGHT 1.0.0
A one-knob vocal chain.
- **The chain**: gate (with breath reduction), tune, clean-up, compression, tone, de-essing, heat, width and space, then level match and a safety limiter at -1 dBFS.
- **One knob**: every preset stores how far each stage goes at 50 and at 100. At 0 it is the dry voice. The ring around the lens shows what each stage is doing.
- **44 presets** by genre and job: pop, rap, trap, R&B, rock, indie, roots, studio rooms, backing vocals, spoken word and utility.
- **It adapts to the voice**: the level is brought to a working level first; the de-esser learns the singer and cuts only the sibilance band; a resonance suppressor cuts ringing notes only while they sound.
- **SPACE**: plate, room and hall, a tempo delay, and six studio rooms from AZIMOTH, all ducked by the voice.
- **LIVE**: zero latency for tracking and streaming. Otherwise 16 ms, reported to the DAW.
- **ADVANCED**: a trim per stage, KEY (Auto listens to the voice), SPEED, DELAY, SPACE and HEAR WHAT IS REMOVED.

## New: TARNISH 1.0.0
The sound of a medium, behind one knob.
- **Six media**: CASSETTE, REEL, VINYL, VHS, SAMPLER and PHONE. The medium sets how every stage behaves and the colour of the window.
- **Eight stages on one transport**: DRIVE, DRIFT, BAND, CRUSH, WEAR, NOISE, ECHO and ROOM. The hiss wobbles with the music, a dropout dulls the sound as it dips, echo repeats go through the medium again.
- **One knob**, with zero latency. At 0 the sound is untouched, bit for bit. The coin tarnishes as each stage works.
- **Repeatable**: everything random is tied to the song position, so the same bar sounds the same every time and a bounce matches playback. NEW TAKE gives another variation.
- **ADVANCED**: a trim per stage, the kind of NOISE, DRIFT speed (free or in time), ECHO time, ROOM (six rooms from AZIMOTH) and HEAR ONLY WHAT TARNISH ADDS.
- **34 presets** by medium, by source and by single stage.
- Since the last test build: the preset "WALKMAN, LOW BATTERY" is now "POCKET PLAYER, LOW BATTERY" (no brand names in the plugin).

## Website
- Pages, PDF manuals, screens, numbered overviews, share images and video demos for SPOTLIGHT (three vocals) and TARNISH (cassette, vinyl, sampler, phone).
- **Home page: a "One knob" section** with SPOTLIGHT, TARNISH and MASTERFUSE. MASTERFUSE moved there from Loudness.
- **Home page: "Skip to all plugins"**, a link at the top right of the scrolling sections, for whoever doesn't want to scroll through every job.
- The suite is 18 plugins.

## Build
- Both plugins are in scripts/plugins.sh, the build workflow, tools/stress and the video tool.

## How it was checked
- Both plugins: their own engine tests, and tools/stress with a memory checker (no memory errors).
- Built as VST3 on Linux. Not built on Windows or macOS before this release: the release build is the first.
- The two test builds were listened to in FL Studio before release.

## Push order
Unzip after v2.33.0. New plugins: push the tag v2.34.0 first, wait for the release build, then push main.

# Noise Division v2.37.0

SPOTLIGHT's delay is rebuilt: eight machines to choose from, echoes that age as they fade, and a level of its own. And a click on the first play is gone.

## SPOTLIGHT 1.1.0
- **A new delay engine.** Every repeat now goes through a machine again (a tape, analogue chips, an early digital unit), so echoes get darker and more worn as they fade, the way they do on the hardware. In 1.0.0 every repeat was the same sound, only quieter.
- **DELAY STYLE** in ADVANCED, eight machines:
  - **Clean**: a plain delay with a soft top.
  - **Studio**: a fast tape, the one for slap.
  - **Loop**: a slow tape loop, dark and wobbly.
  - **Bucket**: long analogue chips, dark and far back.
  - **Ensemble**: short bright chips with their own chorus.
  - **Rack**: an early 12-bit rack delay, clear with a grain.
  - **Dust**: an early 12-bit sampler, gritty.
  - **Diffuse**: each repeat smears further, towards a wash.
- **Every preset that uses the delay picks its machine** (19 of the 44): Studio for the slaps, Loop for the dirty ones, Bucket for the far-back ones, Rack for polished pop and trap, Diffuse for the washes, Dust for the ad-lib throw, Ensemble for the chorus stack, Clean for the glass top line.
- **DELAY LEVEL** in ADVANCED, Off to 150 %: how loud the echoes are, on their own. The SPACE trim moves the reverb and the delay together; DELAY LEVEL moves only the delay, and can bring one in on a preset that has none. Each preset sets it; double-click for the preset's level.
- **Echoes stay clear of the voice**: nothing under 250 Hz comes back, and the top is set to suit the machine.
- **Fixed: the delay's filters were never on.** In 1.0.0 the delay was meant to be band-limited (300 Hz to 4.8 kHz), but the filters were never switched on, so it repeated the full band. The new engine does its own filtering.
- **Fixed: a click on the first play.** A fresh SPOTLIGHT that started playing in the middle of a sound clicked, and then held the voice down for about half a second; the second play was fine. While it was still finding the voice's level it turned the first milliseconds up by as much as 50 dB. Now the first 50 ms run at the gain of a normally recorded voice, and the gain goes to the right place once the level is known. 1.0.0 has this too.
- The ADVANCED drawer has a second row: KEY, SPEED and SPACE on one, DELAY, DELAY STYLE and DELAY LEVEL on the next.
- The hiss of the tape and chip machines is only there while echoes are: nothing reaches the mix from a silent track.
- No latency added (16 ms as before, zero in LIVE).
- **Your projects**: a 1.0.0 project opens with DELAY STYLE on Studio and its delay will not sound as it did. Load the preset again to get the machine it now uses.

## Website
- SPOTLIGHT page and manual updated for 1.1.0: DELAY STYLE and DELAY LEVEL in the features, the overview and the controls, three new answers under troubleshooting, and new pictures of the window.
- The SPOTLIGHT demo videos and audio still show and play 1.0.0.

## How it was checked
- plugins/SPOTLIGHT/tests: 108 measured checks, all pass. New ones: every machine is silent 20 s after the voice has gone, each machine's echoes differ from Clean's, none changes the latency, a preset sets its machine and the project saves it, DELAY LEVEL brings echoes in and takes them out, and a fresh plugin that starts mid-note does not click.
- The click, on a real dry vocal with playback starting mid-phrase, all 44 presets, the largest step between two samples in the first 0.4 s: 1.0.0 0.183 on average (0.241 at worst) on the first play against 0.046 on the second; 1.1.0 0.043 on average (0.071 at worst) on the first play.
- On a real dry vocal the first echo of every machine is within 1 dB of the 1.0.0 echo, so the presets' delay levels stand. In the tail after the last word, the share above 4 kHz went from -15.3 dB to -36.8 dB on FAR-BACK AD-LIB (Bucket), from -16.1 to -22.1 dB on CLOUD AND HAZE (Diffuse) and from -15.3 to -20.2 dB on WARM BOOM BAP (Loop); on SLAP AND PLATE (Studio) it went from -29.7 to -22.8 dB.
- tools/stress: 28 ok and 1 finding, a latency reading on noise that the tool's notes list as the nature of TUNE (it has no pitch to follow on noise). On a voice the reported and the measured latency agree (768 samples).
- CPU: about 4 % of one core with every stage on (48 kHz, Linux; 3.5 to 4.5 % over five runs).
- Built as VST3 and standalone on Linux.

Not checked: by ear, in a DAW, on Windows or macOS. The machines chosen for the presets are set from their names and settings, not from listening. Build it locally and listen before pushing the tag.

One thing left as it was: the same never-switched-on line held a 9 kHz low-pass after the plate, room and hall reverbs. The reverbs are unchanged in 1.1.0, since that is how they were listened to and released.

Also in this package: tools/render/video now shows each plugin's own version number in the pictures it takes (it showed 1.0.0 for every plugin). And scripts/site/manuals.py fits a tall window picture on one page of a manual (SPOTLIGHT's was cut across two pages); other manuals with a tall picture pick this up the next time they are rebuilt.

## Push order
Unzip after v2.36.0 and the "website fixes" commit that follows it. SPOTLIGHT changed: push the tag v2.37.0 first, wait for the release build, then push main.

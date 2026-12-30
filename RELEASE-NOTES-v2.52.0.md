# Noise Division v2.52.0

## New: DECANT 1.0.0, a stem balancer for finished songs
- **Any stereo song into four stems** (drums, bass, vocals and other), separated on your own computer. Nothing is uploaded.
- **TARGET:** a reference song's balance, one of 11 styles, or your own trims. AMOUNT and RANGE (±3 dB by default) set how far it goes.
- **MAKE ROOM before boosting:** the others step back only in the lifted stem's band and only while it plays.
- **BY SECTION:** each part of the song gets its own balance; the lines can be moved by hand.
- **LIVE:** a lighter model splits the sound as it plays, 0.5 s behind, with a fader per stem. After decanting it plays the clean stems.
- STEM EQ, GENTLE EQ toward a reference, PEAK GUARD, A / B, DELTA, and EXPORT to 24-bit WAV. Four extra outputs for the stems.
- **The models are in the download** (inside DECANT.vst3), so it is about 500 MB. The suite grows by the same.
- Needs a processor with AVX2 on Windows and Intel Macs, and macOS 10.15 or newer.

## MASTERFUSE 1.1.2
- Switching from CLEAN to TREE through the plugin's parameters, not by a click, left CLEAN lit. The lit button now always shows the preset that plays. The sound was right before too.

## Website
- DECANT's page and manual, in the **Balance** group (the Mixing group is now two: Balance and Tone). MASTERFUSE's manual updated.

## Checks
- DECANT's and MASTERFUSE's own tests: all OK, with a new one for MASTERFUSE's preset buttons.
- pluginval, strictness 10, seeds 0x1a2b, 0x66406dd and 0x7f00: SUCCESS for both.
- The stress tests under AddressSanitizer: MASTERFUSE 29 ok, no findings; DECANT 28 ok, no findings.
- Linux only: not run in a DAW or on macOS here. Measured, not listened to.

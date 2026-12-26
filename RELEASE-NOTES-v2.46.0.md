# Noise Division v2.46.0

## MASTERFUSE 1.1.0
- **Three presets under the title.** They set how the bands are split, whether the stereo is shaped like a tree, and TRUE PEAK.
  - **MODERN WIDE:** the original MASTERFUSE. The crossover bands are what you hear. True peak on.
  - **CLEAN (the default):** the same tone and the same push, but the crossovers only listen and drive the compressors. What you hear is split by gentle first-order bands that add back to the mix exactly, so a band left at unity changes nothing. Only the gain differences between the bands turn the phase, as a gentle shelving EQ would. True peak on.
  - **TREE:** CLEAN with the stereo shaped like a tree: the deep lows narrowed to half, the low mids and upper mids opened a little, the air above 10 kHz closed, and no band ever pulled out of phase. True peak off, for the most level.
- **Why CLEAN.** A crossover that turns the phase shifts the harmonics of a bass note or a vowel against each other, so their peaks stack higher at the same loudness, and the limiter spends its work on them. Measured at the defaults (the suite's phase test): a held saw bass +2.24 dB and a sung vowel +2.18 dB in MODERN WIDE, against +0.41 dB and +0.59 dB in CLEAN. The tone curve of the two stays within about 0.5 dB.
- **TRUE PEAK.** A new switch in the ADVANCED drawer. On: the limiter reads the wave between the samples, and a slower stage after it (1.5 ms look-ahead, 40 ms release) takes off what the fast stage's gain left between them. The output stays under −0.1 dBTP. Off: the samples only, as before; on loud material the overs between the samples reach about +1.4 to +1.8 dBTP. The presets set it; it can be changed on its own.
- **Projects saved with MASTERFUSE 1.0.x open in MODERN WIDE,** so they keep their sound. TRUE PEAK is on for them, so their output no longer goes over 0 dBTP between the samples.
- **Latency:** 176 samples at 48 kHz (about 3.7 ms; 1.0.1 was 56 samples). It's the same with TRUE PEAK on or off and in every preset, so switching never moves the timing. Your DAW makes up for it.
- **CPU:** about 7 % of one core at 48 kHz on the build machine, measured on the engine alone (1.0.1 was about 5 %), mostly from reading true peaks 8×.
- **Clipping:** there's still no separate clipper stage. The per-band saturation is a soft tanh curve. The limiter's fast stage rounds single bass peaks like a soft clipper, as before. A hard clamp at the ceiling is only a safety net and didn't act on the test material.

## Website
- MASTERFUSE's page and manual: the presets, TRUE PEAK, the new latency, why you would use CLEAN and TREE. New pictures.

## Tools
- tools/stress `prering`: ND_PRE_GAP sets the seconds between the hits, so a plugin with a long tail isn't flagged for its previous hit's tail.

## How it was checked
- **MASTERFUSE's new engine test** (tests/EngineTest.cpp, ALL OK):
  - CLEAN at unity gives back the input exactly.
  - The phase cost of each split.
  - True peak against an 8× meter on loud band-limited test music, pushed 9 dB: −0.100 dBTP with TRUE PEAK on, in all three presets. Off: +1.35 to +1.77 dBTP, with the sample peak at −0.10 dBFS.
  - TREE leaves a mono sound alone. It measured −5.7 dB of side at 50 Hz, 0.0 dB at 1 kHz and −10.5 dB at 14 kHz.
  - Switching the split, the tree and true peak while playing: no clicks.
- **pluginval** at strictness 10 on the Linux VST3, three random seeds: SUCCESS.
- **tools/stress (ASan):** 29 of 29 ok.
- **Phase, pre-ringing and principles** for each preset:
  - True peak at the defaults was −0.08 dBTP (MODERN WIDE), −0.09 (CLEAN) and −0.01 (TREE). 1.0.1 read +0.72 dBTP.
  - Pre-ringing is unchanged from 1.0.1: within the last 0.3 ms before a hit, from the high band's oversampling filters.

Not checked: any of this in a DAW, or run on Windows or a Mac. Everything was measured, not listened to.

## Push order
Main was pushed first. Make the tag v2.46.0 on main from github.com (Releases, Draft a new release), which starts the release build.

# Noise Division v2.46.1

## MASTERFUSE 1.1.1
- **CLEAN is fitted to MODERN WIDE** (TREE uses the same fit, since it's built on CLEAN). MODERN WIDE is the model fitted to the reference, so CLEAN now follows it more closely:
  - **What was measured:** every AMOUNT point (0, 25, 50, 75 and 100 %) at input levels from −30 to −8 dB RMS. The tone was compared on pink noise in third octaves, and the saturation on the harmonics of 60 Hz, 1 kHz and 5 kHz.
  - **Two values changed:** CLEAN's upper gentle split moved from 2.5 kHz to 2.26 kHz, and its saturation drive went up 10 %. Its overlapping bands share each tone between them, so each band saturated less than in MODERN WIDE.
  - **Result for the tone:** CLEAN now stays within 0.56 dB of MODERN WIDE (0.13 dB rms), where it was within 0.71 dB.
  - **Result for the distortion:** 0.7 dB rms from MODERN WIDE, where 1.1.0 was 1.6 dB rms off, about 15–20 % less distortion. For example, a 60 Hz tone at −6 dBFS with AMOUNT 50 %: 3.15 % in MODERN WIDE, 3.11 % in CLEAN (it was 2.63 %).
  - **Phase:** CLEAN still adds only +0.46 dB on a held saw bass and +0.59 dB on a vowel, against +2.2 dB in MODERN WIDE.
- **AIR and TREE checked together.** AIR is the same EQ on left and right, so it doesn't change the stereo, and TREE comes after it. TREE's change to the width measured the same with AIR on or off, to within 0.01 dB in every band.
- tests/CleanMatch.cpp: the CLEAN-against-MODERN-WIDE measurement, kept for later fits.

## Website
- MASTERFUSE's CLEAN and TREE demos rendered again with the new fit. MODERN WIDE didn't change.

## How it was checked
- **MASTERFUSE engine test:** ALL OK.
- **pluginval** at strictness 10, three seeds: SUCCESS.
- **tools/stress (ASan):** 29 of 29 ok.
- **Phase, pre-ringing and principles** on CLEAN and TREE: no changes beyond the fit. True peak was −0.09 dBTP (CLEAN) and −0.01 dBTP (TREE, TRUE PEAK off). Pre-ringing is as before: within 0.3 ms before a hit, from the high band's oversampling.

Not checked: any of this in a DAW, or run on Windows or a Mac. Everything was measured, not listened to.

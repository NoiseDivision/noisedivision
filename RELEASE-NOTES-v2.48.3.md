# Noise Division v2.48.3

## TARE 1.2.1
- **New preset: MONO LOWS, CALM 4-5 KHZ, WIDE AIR.** A mastering shape for the stereo image:
  - the lows mono under about 200 Hz (BASS MONO SUM at 200 Hz);
  - the harsh 4–5 kHz range narrower (WIDTH BY BAND: 70 % from 3 to 6.5 kHz);
  - the air on top wider (130 % above 6.5 kHz).
  - **Measured on noise with a wide stereo image:** side −45 dB at 50 Hz, −12 dB at 150 Hz, −3 dB at 250 Hz; about −3 dB at 4 kHz and −2.4 dB at 5 kHz; +1.2 dB at 8 kHz, +2.1 dB at 10 kHz, +2.7 dB at 12.5 kHz. The middle (mono) is unchanged at every frequency.
- TARE now has 16 presets. Sessions that use one of the old presets load exactly as before (the new one comes last).

## Checks
- The plugin test (all 16 presets keep TRIM, GAIN and MATCH PAIR; the first is transparent again): all OK. pluginval, strictness 10, two seeds: SUCCESS. Linux only; not run in a DAW or built on Windows or macOS here.

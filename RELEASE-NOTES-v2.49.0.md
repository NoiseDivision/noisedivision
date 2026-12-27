# Noise Division v2.49.0

## TARE 1.3.0
- **New: DIFFERENCE**, on a MATCH PAIR's AFTER. Put one TARE first on the master (BEFORE) and one last (AFTER), with the same pair number, and play the song. AFTER shows what the chain between them changed:
  - **LOUDER / QUIETER**: how much louder the chain made the song, weighted like LUFS.
  - **LOWS · MIDS · TOP**: how much each band (under 200 Hz, to 4 kHz, above) went up or down once both are at the same loudness.
  - **changed %**: everything else (limiting, compression, saturation, width): what is left of AFTER, at BEFORE's loudness, less BEFORE, in % of the level. A gentle master often changes 2 to 3 %.
  - **HEAR DIFF** plays only what changed. Never saved; off when the window closes.
- **How:** BEFORE now shares the audio it sends into the chain with its AFTER (as it already shared its loudness). AFTER finds how late the chain is, to a fraction of a sample (oversampled plugins are often late by a fraction), and whether it flips the polarity; it tells a minimum-phase EQ apart from a delay by the EQ's own gain curve. Nothing is added to the latency; the meters read over everything played since the pair lined up.
- **Limits:** both TAREs must run in the same process (a DAW that sandboxes each plugin separately keeps them apart), one BEFORE per pair, and the chain may be at most 0.75 s late. It needs a few seconds of the song before the first reading.

## Accuracy, measured
- Three demo mixes (14, 33 and 69 s), at 44.1, 48 and 96 kHz, through 15 chains (minimum- and linear-phase EQ, a tilt EQ, 4x oversampled saturation and resampling with fractional delays, SNAPLINE light to hard, TARE's width preset, a flipped polarity, gain and delay alone), fed to the two TAREs block by block as a DAW does.
- Against a reference worked out from the source file with each chain's true delay: changed % within 0.15 dB (as a level), LOUDER and the three bands within 0.03 dB; the delay found within 0.05 samples every time. Gain and delay alone read unchanged.
- Also when BEFORE started earlier than AFTER, and when the host runs AFTER before BEFORE.

## Checks
- TARE's plugin test, with four new checks (a chain's reading against the whole-signal reference, HEAR DIFF's level, LOUDER and the bands, gain and delay reading unchanged): all OK. pluginval, strictness 10, seeds 0x1a2b, 0x66406dd and 0x7f00: SUCCESS. The meter under AddressSanitizer and UBSan: clean.
- Linux only: not run in a DAW or built on Windows or macOS here. Measured, not listened to.

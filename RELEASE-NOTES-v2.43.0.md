# Noise Division v2.43.0

## SPOTLIGHT 1.2.0
- **A linear-phase high-pass.** Outside LIVE, the high-pass in the clean-up now runs in linear phase: it takes the rumble away without turning the phase of the voice. A filter that turns the phase shifts a held vowel's harmonics against each other and raises its peaks, so the compressor and the limiter work on nothing. Measured on a voice-like buzz at 147 Hz: the peaks come out 1.2 dB higher, where the minimum-phase high-pass raised them by 7.0 dB.
- **What it costs.** The latency goes from 16 ms to about 69 ms, which your DAW makes up for. A linear-phase cut rings a little on both sides of a hit: on a recording of real P and B sounds, the strongest pops get the cut's ringing about 27 dB under the pop, 1 to 5 ms ahead of it; on most of them it stays under the room tone.
- **LIVE is unchanged:** zero latency, and there the high-pass is minimum phase as before.
- SPOTLIGHT's own latency and delay-level tests now follow the reported latency (they assumed the old 16 ms).

## STITCH 1.0.1
- The help gives the ceilings to use: -1 dBTP for streaming (-2 if the master is louder than -14 LUFS), -0.2 for a club master, and the limiter before it set to the same ceiling. It no longer says -0.2 dBTP suits streaming. The sound is unchanged.

## Website
- SPOTLIGHT's page and manual: the linear-phase high-pass, the new latency, LIVE. Its pictures show v1.2.0.
- STITCH's page and manual: version 1.0.1.
- Mastering workflows: SAUCE on SLOW-COOKED for the musical elements; CHAINR makes room for the drums.

## How it was checked
- **SPOTLIGHT's own tests** (tests/EngineTest): all pass, with the latency measured at exactly the reported 3,328 samples.
- **pluginval** at strictness 10 on the Linux VST3, three random seeds: SUCCESS.
- **tools/stress (ASan):** 28 of 29 ok. The one finding is the known one for SPOTLIGHT (TUNE on noise has no pitch to follow, so the measured delay wanders by a few dozen samples); the released SPOTLIGHT 1.1.0 shows the same at the same settings.
- **Phase:** a voice-like buzz's peak +1.21 dB (LIVE: +7.02 dB). Principles: level, true peak, mono, low-end width, distortion and DC as in 1.1.0.
- **Pre-ringing:** tools/stress `prering` on a synthetic plosive, and the new `render` mode on a recording of real P and B sounds (eleven plosives), comparing the high-pass on and off in both versions.
- **STITCH:** its plugin tests pass with the new help text.

Not checked: any of this in a DAW, or run on Windows or a Mac. Everything was measured, not listened to.

## Push order
Main was pushed first. Make the tag v2.43.0 on main from github.com (Releases, Draft a new release), which starts the release build.

# TARNISH 1.0.0: what was checked

The sound of a medium, behind one knob. Everything below is measured in-process on Linux (tests/EngineTest.cpp and the
suite's tools/stress); it was then listened to in FL Studio before release.

## What it is

- One knob (TARNISH, 0 to 100). At 0 the sound is untouched, bit for bit. No latency.
- Six media on the front: CASSETTE, REEL, VINYL, VHS, SAMPLER, PHONE. The medium sets how every stage behaves, and the
  colour of the window. Changing it keeps the preset's settings.
- Eight stages. Each owns a sector of the coin; tarnish creeps in from the rim as the stage works harder.
  - DRIVE: the medium's saturation. Highs saturate first. It follows the track's level.
  - DRIFT: wow, flutter and a slow wander of the pitch; the channels move a little against each other.
  - BAND: what the medium can carry (top, bottom, tape's bass bump, a record's mono bass, a phone's middle).
  - CRUSH: a low sample rate and few bits; on PHONE, the telephone's 8-bit companding.
  - WEAR: dropouts that also dull the sound, a level that wanders, channels that drift apart.
  - NOISE: hiss, crackle, rumble, hum. Generated, never a loop.
  - ECHO: a delay inside the medium, so every repeat is recorded and played back again.
  - ROOM: a real room (six, from AZIMOTH) that the sound is played in before it reaches the medium.
- The stages share one transport, which is the point of the plugin:
  - the hiss is written before the pitch drift, so it wobbles with the music;
  - a dropout dips the level and dulls the top at the same time;
  - tape hiss rises under loud passages;
  - a record's rumble thumps once per turn, in step with its wow;
  - echo repeats pass through the whole medium again.
- NEW TAKE gives another variation of everything random. A take is tied to the song position: the same bar sounds the
  same every time, and a bounce matches what you heard (while the host is playing; stopped, it just runs).
- ADVANCED: a trim per stage (-100 = off, +100 = twice as much, and it brings in a stage the preset leaves out), the
  kind of NOISE, DRIFT speed (free or synced to tempo), ECHO time, ROOM, and HEAR ONLY WHAT TARNISH ADDS.
- LEVEL MATCH keeps the result as loud as the untouched sound.
- "?" turns hover help on for everything. A | B compares two settings. The window scales from 60 to 200 %.
- 34 presets: by medium, by source (keys, drums, bass, guitar, mix bus), and one-stage presets (just the hiss,
  just the wobble, just the crackle, just the room).

## Checks

- tests/EngineTest.cpp: the knob at 0 is bit-exact; no latency; the host's bypass leaves the sound untouched;
  30 dB quieter in gives 30 dB quieter out; the same bar played twice is identical and NEW TAKE differs; blocks of
  512, 64 and 333 give the same output; mono tracks; silence in gives exact silence; in every preset the noise is gone after the track stops (1.0.1); every preset stays
  finite on clipping noise with every trim up; HEAR ONLY WHAT TARNISH ADDS on a hiss-only preset is only the hiss.
- tools/stress (with a memory checker): random settings, blocks of 1, 333 and larger than announced, 22 to 192 kHz,
  a mono track, bad samples from upstream, saved and damaged state data, odd transport, audio on its own thread
  while the window opens and closes. No memory errors.

## Known limits

- DRIFT delays the sound by 4 to 7 samples (about 0.1 ms) while it works: that is how the pitch moves. It is not
  reported as latency.
- CRUSH is a sample rate and bit reducer. It does not imitate MP3-style codecs.
- ECHO is straight stereo (no ping-pong), and there is no tape stop yet.

## Local checks

`cmake -DTARNISH_TESTS=ON`, then `TarTest` (engine checks; `TarTest file.wav` runs them on your audio, `TarTest x bench`
gives CPU per preset), `TarRender in.wav out.wav preset=NAME amount=60` (renders a file; `listen=1` = only what is
added), `TarShot outDir audio.wav` (window pictures; add `bench` for paint cost).

## 1.0.1
- The medium's noise (hiss, crackle, rumble, hum, buzz, static) is now only there while the track plays. Before, it ran
  all the time, also on a silent track and with the song stopped.
- "Playing" means the input is above -70 dBFS and within 50 dB of the track's working level.
- Song running: the noise stays through gaps of up to 2.5 s, then fades (0.3 s time constant) to exactly nothing.
  Song stopped, or a host that gives no position: it goes 0.15 s after the last sound.
- Comes back within a few milliseconds when the track starts again. Echo and room tails are not cut.
- Measured, not listened to: silence in gives digital silence; every preset with the noise trim up is under -100 dBFS
  8 s after the track stops and at nothing 30 s after; a track 60 dB quieter still gets its hiss.

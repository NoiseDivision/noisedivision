# QUENCH: what has been checked, and how

Nothing here was judged by ear. The checks below are measurements on made-up tracks (a drum loop and a sung line
built in `tests/Common.h`), run on Linux.

## Engine tests (`-DQUENCH_TESTS=ON`, target `QnTest`): 66 pass
- Silence in gives exact silence out; a NaN or an infinity from upstream does not stick.
- AMOUNT at 0 leaves the sound unchanged, in every job.
- Every job on drums and on the voice at AMOUNT 65: threshold, ratio, attack and release land in sane ranges;
  the level out stays within 1.5 dB above the level in; peaks never rise more than 4 dB (TAME: not at all).
- Peak-to-average: the voice comes out flatter in LEVEL, TAME and UP FRONT (12.4 dB down to 9.0 in TAME). On the drum
  loop TAME at 65 only holds it level (15.0 to 14.9 dB): its threshold sits under the whole kick, so body and peak
  come down together. This is the first thing to tune by ear.
- What it learns: the drum hits rise in about 1 ms and come about 110 ms apart; the voice rises slower.
- PUNCH keeps more peak-to-average than TAME on drums.
- DELTA plus the result is the untouched sound (CLEAN, make-up 0), to within 0.0000001.
- AHEAD (0 to 20 ms, the range of Pro-C 3's look-ahead) is reported to the host and the sound is exactly that late; host bypass is as late. TAME on auto looks
  1 ms ahead; the other jobs add no latency.
- A value set by hand is used as set; picking a job hands everything back to auto.
- CLEAN adds no harmonics (-164 dB on a 1 kHz tone); WARM about -35 dB; GRIT about -30 dB.
- EXT IN: a loud sidechain ducks a quiet track.
- 44.1, 96 and 192 kHz with blocks of 333 samples; a mono track; settings and the preset name survive save and
  reload; all 17 factory presets load.

- QUALITY 2x, 4x and 8x: 31, 38 and 41 samples of delay at 48 kHz, reported, and the sound is exactly that late.
  GRIT on a loud 9 kHz tone: aliasing -29.8 dB at 1x, -61.7 dB at 4x.
- RANGE 6 dB: the peaks come down 2.7 dB instead of 7.9. HOLD 300 ms keeps the level down between hits (6.3 dB lower
  than without). SAFE with 24 dB of make-up: the peak is -0.10 dBFS.
- LOCK: the threshold stays put on a track 20 dB quieter; unlocked it moves by 4.4 dB.
- BEAT 1/4 at 120 bpm: a steady tone ducks exactly once per beat.

## Window (`QnShot <folder>`, needs a display or xvfb)
Renders the window to PNGs with sound running through it, checks that UNDO takes a change back, and with a second
argument times one repaint of the whole window (16.8 ms at 200 % on the build machine; in use only the display and
the knob repaint).

## Stress run (`tools/stress`, with the memory checker)
29 ok, 0 findings.

## Not done yet
- Listening: the five jobs and three characters still need tuning by ear on real tracks. A local Windows build has had
  a first listen by the author; nothing has been tuned from it.
- The release build (Windows and macOS, VST3, AU and the app) is made by GitHub for the first time with v2.36.0. The AU
  and macOS have not been run at all.
- In a DAW: sidechain routing (EXT IN), latency compensation with AHEAD and QUALITY, and automation.
- User presets can be saved and loaded, not yet renamed or deleted from the plugin.

## CPU and memory (`QnBench`, Release, Linux, one core of the build machine)
Processing a second of sound takes this share of that second. Before and after the optimisation pass:
- LEVEL, clean: 0.20 % to 0.13 %. PUNCH, warm: 0.50 % to 0.40 %. TAME, grit, look-ahead: 0.41 % to 0.29 %.
- QUALITY 4x: 3.1 % to 2.0 %. QUALITY 8x: 6.1 % to 3.9 %.
- Memory held by one instance: 3.1 MB to 0.2 MB at QUALITY 1x (0.4 MB at 8x). No allocations on the audio thread.
What changed: decibel maths with exp and log instead of pow and log10; no dB worked out for sound under the
threshold; the listening filters worked out only when moved; the oversampler built only for the QUALITY in use, for two
channels instead of four (the sidechain pair only with EXT IN).

Drawing (`QnShot <folder> perf`): the display and the crucible, the two parts redrawn 30 times a second, took 5.7 ms
a frame at 100 % and 17.5 ms at 200 %; now 3.5 ms and 9.6 ms. The crucible's ring and glow are drawn once at screen
size, its molten metal is drawn small and enlarged, and with no sound and the knob at rest it is redrawn 15 times a
second instead of 30.

## Bug check of the final version
- The engine compiled with `-Wall -Wextra -Wshadow -Wconversion`: one name that shadowed another, renamed; nothing
  that points at a fault.
- `QnTest` built with the address and undefined-behaviour checkers (`-fsanitize=address,undefined`): 66 pass, no
  report. The stress run (address checker, window included) is clean: 29 checks, no findings.
- Benchmark unchanged after the pass: LEVEL clean 0.13 %, QUALITY 8x 3.9 %, 0.2 MB held, no allocations on the
  audio thread.
- Not checked by these tools: the window's code under the undefined-behaviour checker, any DAW, Windows, macOS.

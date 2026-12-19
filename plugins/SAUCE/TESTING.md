# SAUCE 1.1.0 test build: ALIGN

A test build. Nothing here is released. It has the same plugin ID as SAUCE 1.0.0, so installing it replaces 1.0.0;
projects saved with 1.0.0 open as before (ALIGN is off in them).

Everything below is measured in-process on Linux. It has not been listened to, run in a DAW, or built on Windows or
macOS yet.

## What ALIGN does

On a BODY or BASE track, ALIGN lines the low end (25 to 300 Hz) up with an anchor, so the two add up instead of
cancelling, before SAUCE makes room.

- The anchor is the sidechain input if something is playing there. Otherwise it is the HERO with the highest WEIGHT
  in the same GROUP (normally the kick), found without any routing.
- Without a sidechain it only learns while the DAW plays (it needs the song position). With a sidechain it also learns
  when the DAW is stopped.
- It learns over a few hits (about 2 to 6 seconds of both sounding together), then locks. The lock is saved with the
  project and used from the first sample after a reload, so a bounce does not learn again.
- The correction is a polarity flip, one phase rotation (a first-order all-pass), or both. No level change at any
  frequency, no latency, the same on left and right.
- It only acts if the low end of anchor + track gains at least 0.3 dB. Otherwise it says IN PHASE and leaves the
  track alone.
- If the sounds change and another correction is clearly better (1 dB) for about 2 seconds of both sounding, it
  learns again by itself. To learn again at once: switch ALIGN off and on.
- The HERO is never changed. ALIGN off, IN off, or role OFF: the track passes bit for bit.
- Presets and A / B never switch ALIGN.

Readout next to the button: SET A ROLE, ANCHOR (this track is the HERO), NO HERO, PRESS PLAY, LEARNING n %,
LOCKED +x dB (how much the low end of the two gains), IN PHASE.

Put SAUCE last on the track (or on the bus, if the bass is several layers), so nothing after it moves the phase again.

## What to test in FL Studio

1. Kick with SAUCE as HERO, bass with SAUCE as BODY, same GROUP, ALIGN on, press play. Does it reach LOCKED or
   IN PHASE within a few seconds? Does the low end sound fuller, the same, or worse? Compare with ALIGN off.
2. **The important one.** Put a plugin with latency (a linear-phase EQ, a lookahead limiter) before SAUCE on the
   bass track, and learn again. Without a sidechain ALIGN trusts the song position the host reports. If FL reports
   the same position to tracks whose audio is shifted by delay compensation, the result will be wrong: the readout
   or the sound changes compared with step 1. Please tell me what happens.
3. The same with SLOW-COOKED on the bass track (it adds 21 ms of latency itself).
4. Route the kick to SAUCE's sidechain on the bass track and learn again. This route does not depend on the song
   position. Does it land on the same readout as step 1?
5. Save, close, reopen: the readout should say LOCKED at once, before pressing play. Bounce and compare with playback.
6. Loop a section, jump around, change tempo: it should stay locked.

## Fixes that came out of the code review (also in this build)

- Bypassing SAUCE from the host in SLOW-COOKED let the sound through 21 ms early (the latency was reported but not
  applied). It now passes the dry sound with the right delay, and a bypassed track stops asking the others for room.
- The latency change (QUICK / SLOW-COOKED) was reported to the host from the audio thread. It is now reported from
  the message thread (during a bounce still at once).
- In a bounce that runs slower than real time (a heavy project), the other tracks could count as "gone" after 0.4 s of
  wall-clock time and the cuts would fade out, so the bounce could differ from playback. A bounce now waits 5 s.
- Two counters of sidechain silence could overflow after about 12 hours of running without a sidechain. Harmless in
  practice, fixed.
- 1.1.1: one NaN or infinite sample from a plugin earlier in the chain left SAUCE broken until it was reloaded. Such
  samples are now treated as silence (found by tools/stress; everything else in it passes).
- The new parameter has its own version number, so the parameter order in Logic (AU) does not shift.
- Up to 256 instances in a project (was 64), and a track can listen to 32 sources (was 16). If the limit is ever hit,
  the window says so instead of the instance working alone silently.
- A track switched out with IN asks the others for nothing (a HERO with IN off used to keep asking). Its row in
  INGREDIENTS says SWITCHED OUT.
- SLOW-COOKED no longer claims lookahead for linked tracks: the tooltip and the KICK + BASS · SLOW-COOKED recipe text
  say what it does (see below).

## SLOW-COOKED and lookahead (measured, tests/CookTest.cpp)

A steady 70 Hz tone (BODY) under a short kick (HERO), CHOP, ATTACK 1 ms, 48 kHz. When the cut is half way down,
against the kick's onset:

| COOK | Kick heard through | Half depth |
|---|---|---|
| QUICK | LINK | 12 ms after |
| SLOW-COOKED | LINK | 16 ms after |
| QUICK | sidechain | 11 ms after |
| SLOW-COOKED | sidechain | 6 ms before |

So SLOW-COOKED looks ahead only at its sidechain. With linked tracks it is the cleaner cut, about 4 ms later than
QUICK. This is not changed in the code; the manual and the website now say it and give the workflow.

## Found, not changed

- Hosts that run each plugin in its own process (bridged or sandboxed) keep the instances from meeting. Fixing this
  means moving the board to shared memory between processes: a bigger change that has to be tested on Windows and
  macOS before it replaces what works. Not in this build.

## Checks run here (tests/AlignTest.cpp, all pass)

Kick (HERO) + bass (BODY), 16 s, ALIGN learning from scratch:

| Case | Sum of the two, change | Best possible | Bass level |
|---|---|---|---|
| Bass upside down | +3.5 dB | +3.2 dB | 0.00 dB |
| Bass 90 deg late | +0.5 dB | +0.2 dB | 0.00 dB |
| Bass 120 deg early | +4.2 dB | +3.9 dB | 0.00 dB |
| Bass already in phase | +0.3 dB | 0.0 dB | 0.00 dB |
| Moving bassline, upside down | +0.5 dB | +0.6 dB | 0.00 dB |
| Moving bassline, 90 deg late | +0.2 dB | +0.3 dB | 0.00 dB |
| Sidechain, host stopped, upside down | +3.5 dB | +3.2 dB | 0.00 dB |
| Sidechain, host stopped, 120 deg early | +4.2 dB | +3.9 dB | 0.00 dB |

("Best possible" is the bass generated in phase with the kick. A rotation can beat it by a little because it also
moves the overtones.)

Also: ALIGN off bit-exact; HERO never changed; IN off bit-exact; no HERO gives NO HERO and an untouched track; a part
with no low end keeps its level; block 512 and 64 give the same gain (0.07 dB apart); the lock survives save and
reload and is used from the first block; host bypass in SLOW-COOKED gives the dry sound delayed by 1024 samples;
when the bass is turned over after the lock, ALIGN learns again (the sum ends +0.4 dB above no ALIGN); a bass under
a kick is cut 7.5 dB with the HERO in and 0.00 dB with the HERO switched out.

## Building

Copy this folder to `plugins/SAUCE/` and `ci/sauce-test-build.yml` to `.github/workflows/`, push to main without a
tag, and run "SAUCE test build" in Actions. Locally: `cmake -DSAUCE_TESTS=ON`, build `AlignTest`, run it
(`AlignTest out.png` also renders the window).

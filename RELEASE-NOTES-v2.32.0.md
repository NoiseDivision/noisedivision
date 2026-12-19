# Noise Division v2.32.0

## SAUCE 1.1.0
### New: ALIGN
On a BODY or BASE track, ALIGN turns the low end (25 to 300 Hz) into phase with an anchor, so the two add up instead of cancelling, before SAUCE makes room.
- **The anchor** is the sidechain input if one is routed. Otherwise it is the HERO with the highest WEIGHT in the group, normally the kick, with no routing.
- **Learning**: a few hits while both play, then it locks. Without a sidechain it learns while the DAW plays.
- **The correction** is a polarity flip, a phase rotation, or both. No level change, no latency, and the HERO is never touched.
- **Saved with the project**: a reloaded project corrects from the first sample. If the sounds change and the lock stops helping, it learns again. Off and on: learn again now.
- **Readout** next to the button: PRESS PLAY, LEARNING, LOCKED and the dB the low end gained, or IN PHASE.
- Recipes and A / B never switch ALIGN. Put SAUCE last on a track that uses it.

Measured with a test kick and bass: a bass that was upside down gains 3.5 dB in the sum with the kick, one 120 degrees early gains 4.2 dB, and the bass's own level stays the same.

### SLOW-COOKED and lookahead
SLOW-COOKED looks ahead only at its sidechain input. With linked tracks it is the cleaner cut, not the earlier one. Measured on a bass under a kick (CHOP, ATTACK 1 ms), the cut is half way down:
- QUICK, linked tracks: 12 ms after the hit
- SLOW-COOKED, linked tracks: 16 ms after the hit
- SLOW-COOKED, kick on the sidechain: 6 ms before the hit

The processing is unchanged. The tooltip, the KICK + BASS · SLOW-COOKED recipe text, the manual and the website now say this and give the workflow: SLOW-COOKED for sustained sounds, QUICK (or a routed sidechain) for anything that makes room for a kick or a snare.

### Fixes
- **Bypass in SLOW-COOKED**: bypassing SAUCE from the DAW let the sound through 21 ms early. It now passes the dry sound at the right time, and a bypassed track stops asking the others for room.
- **IN off**: a track switched out with IN asks the others for nothing. A HERO with IN off used to keep asking. Its row in INGREDIENTS says SWITCHED OUT.
- **Slow bounces**: in a bounce that runs slower than real time, linked tracks could count as gone and the cuts faded out, so the bounce could differ from playback.
- **Big projects**: up to 256 instances (was 64), and a track listens to up to 32 sources (was 16). If the limit is hit, the window says so.
- The latency change between QUICK and SLOW-COOKED is reported to the DAW from the right thread.
- Projects saved with 1.0.0 open as before, with ALIGN off.

### Known
- ALIGN with no routing trusts the song position the DAW reports. If a plugin with latency sits before SAUCE on that track and the result sounds wrong, route the kick to SAUCE's sidechain.
- DAWs that run each plugin in its own process still keep the instances apart.

## Website and manual
- SAUCE page and PDF manual: ALIGN, the SLOW-COOKED workflow with the measured numbers, new tips and troubleshooting entries.
- The screens, the numbered overview and the share image show the ALIGN button. The video demos still show the 1.0.0 window.

## Push order
Unzip after v2.31.1. SAUCE changed: push the tag v2.32.0 first, wait for the release build, then push main.

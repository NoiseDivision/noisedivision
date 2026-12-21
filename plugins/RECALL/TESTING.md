# RECALL 0.5.9, test build

A delay with eight machine characters. Not yet run in a DAW, and not yet built on Windows or macOS: the numbers below come from
test programs on Linux, not from listening.

## Build it
Copy this folder to `plugins/RECALL/` and `ci/recall-test-build.yml` to `.github/workflows/`, push to main without a tag,
then run "RECALL test build" in the Actions tab. The plugin files are under Artifacts.

## What to listen for
1. **The eight styles.** Same source, same time, feedback about 50 %: does each one sound like its machine?
   CLEAN, STUDIO (fast reel), LOOP (slow tape loop), BUCKET (dark chips), ENSEMBLE (bright chips with chorus),
   RACK (early 12-bit), DUST (8-bit toy), DIFFUSE (smears into a wash).
2. **Ageing.** Each repeat should be a little darker and dirtier than the one before, most on LOOP, BUCKET and DUST.
3. **Time changes.** Turn TIME while it repeats: tape styles slide, chip and rack styles jump in pitch, CLEAN and DIFFUSE do neither.
4. **CLEAR.** On a vocal with CLEAR up, the echoes should step back while the voice is there and return in the gaps.
   With a track routed to the sidechain, they should also step back for that track.
5. **THROW AUTO.** Only the end of each phrase should be echoed. If words inside a phrase get thrown, raise THROW GAP;
   if phrase ends are missed, lower it. THROW TAIL sets how much of the ending is sent.
6. **THROW HOLD.** Hold the THROW button (or automate "Throw Hold") to send only then.
7. **Feel.** SWING moves every other repeat late or early, FEEL rushes or drags all of them, ACCENT makes odd or even repeats louder.
8. **Feedback above 100 %.** It should sing and stay bounded, not blow up.

## New in 0.5.9: KILL

- **KILL** button, under THROW between CUT and MORE (MORE is narrower now). One click stops the echoes at once: the delay is
  emptied with a 20 ms fade, so it does not click. What comes in afterwards is echoed as usual.
- It works in every THROW mode and empties a frozen loop too (FREEZE stays on; the loop is then empty).
- It can be automated: the parameter is called "Kill". Each time it goes on, the delay is emptied once; leaving it on does not mute.
  It is not stored in presets.
- Stopping the song is as in 0.5.7: the delay is emptied only when REPEATS is at 98 % or more.

## New in 0.5.8: less tape on LOOP, AGE that goes down to clean, preset values

**LOOP and AGE**
- LOOP's saturation is toned down (drive 4.0, was 5.8; a little less even-harmonic bend).
- AGE now takes the saturation down to nearly nothing. Before, AGE at 0 % still kept 40 % of it, so "nearly new" was not.
  This holds for every style with tape or chip saturation (STUDIO, LOOP, BUCKET, ENSEMBLE); at AGE 100 % only LOOP changes.
- Measured on LOOP, one pass, a 220 Hz tone at -18 dBFS, the 3rd harmonic against the tone:

  | AGE | 0.5.7 | 0.5.8 |
  |---|---|---|
  | 0 % | -44.5 dB | -71.7 dB |
  | 20 % | -40.2 dB | -56.2 dB |
  | 35 % | -38.0 dB | -50.3 dB |
  | 100 % | -36.1 dB | -42.0 dB |

  At -6 dBFS and AGE 100 %: -23.4 dB (was -20.7), and the tone is squeezed by 4.3 dB (was 6.9).
- Wow, flutter, hiss and the dark top of LOOP are as they were.

**Presets**
- KEYS, a little less AGE on all six: TAPE HALO 80 % (was 100), DUSTY ANSWER 125 % (150), NEARLY NEW TAPE 20 % (35),
  ELECTRIC PIANO ECHO 80 % (100), PIANO, FAR ROOM 80 % (100), STAB THROW 80 % (100).
- KEYS: NEARLY NEW TAPE with both changes: the 3rd harmonic at -18 dBFS goes from -38 dB to -56 dB.
- DRUMS: ROOM SLAP: WET 30 % (was 36). DRUMS: HAT SHUFFLE: WET 20 % (was 36).

## New in 0.5.7: echoes that never ended

With the repeats at 86 % a throw has to die away by itself. In six of the eight styles it did not: the loop held a sound
for ever, at any setting from about 80 % up. Measured (one second of sound thrown in with HOLD, the level a minute later):

| style | 0.5.6 | 0.5.7 | what held it |
|---|---|---|---|
| STUDIO | -39 dBFS, for ever | -156 | the head bump (+1.5 dB a pass on top of the feedback) |
| LOOP | -14 dBFS, for ever | -194 | the head bump (+3.5 dB), and its own hiss coming round again |
| BUCKET | -25 dBFS, for ever | silent | the compander: it raised the front of every repeat |
| ENSEMBLE | -21 dBFS, for ever | silent | the same |
| RACK | -68 dBFS, for ever | silent | the 12-bit converter: a tail sat on its last step |
| DUST | -92 dBFS, for ever | silent | the same |
| CLEAN, DIFFUSE | died away | the same | |

- The head bump is now held to what the feedback leaves room for: all of it up to about 64 % on LOOP (82 % on STUDIO),
  less above, none from 96 %. Under those settings the styles measure as before.
- The compander's two halves now listen to the same signal, so they cancel on the front of a sound as well. A side effect:
  BUCKET and ENSEMBLE repeats now fall by what REPEATS says (6.1 dB a repeat at a 6 dB setting; it was 5.6).
- The 12-bit converters (RACK, DUST) round towards zero. The cost: a third harmonic at about -62 dB under a -18 dBFS tone
  (it was under -77), which is at the level of their own noise.
- The hiss is never more than a fifth of the sound it rides on, so it cannot hold itself open.
- HOLD with REPEATS over 100 % (DUB: RUNAWAY, 102 %): the echoes build while THROW is held, and die away at 90 % once it is
  let go. Measured: still going after 20 s held; silent a minute after letting go.
- When the song stops and REPEATS is at 98 % or more (which never ends), the delay is emptied. Under 98 % the echoes ring
  out as before. FREEZE is left alone.
- Every factory preset checked: a minute after the sound stops, all are silent except AMBIENT: FROZEN TAPE (96 %, still
  fading, at -47 dBFS), which is what that preset is for.
- New tests: every style at 86 % has died away 35 s after a held throw; RUNAWAY; the stop.

## New in 0.5.6: the first throw after LEARN came out bent

- What happened: listening live, the first pass of the delay is shorter (the plugin reads the input a little late, and the
  pass makes up for it). With the map it was full length. The switch from one to the other is a change of delay time, and a
  delay glides to a new time. But a pass that has been silent for a while goes to sleep, and asleep it did not glide: it
  kept the old length and slid to the new one under the next sound that came in. That sound was the first throw. The second
  time through, the pass already had the right length.
- Fixed in two places. The map now sends through the same look-back as live listening, so the first pass has the same
  length with the song running or stopped and there is nothing to glide. And a pass that holds no sound takes a new delay
  time at once, asleep or not: that also covers TIME or a preset changed in a silence.
- Reproduced in a test: learn, leave the song stopped for 8 s, play. In 0.5.5 the first throw differs from a clean start
  by 0.144 (full scale 1.0); now by 0.00000.
- VOCAL: THROW THE LAST WORD: WET 50 % (was 30). VOCAL: QUIET UNDER, THROW AT THE END: LEVEL 50 % (was 20).

## New in 0.5.5: arrows beside the presets, two presets retuned

- Two arrows right of the preset selector: the preset before and the next one, in the order of the menu (DEFAULT, then
  group by group, then your own). After the last it starts again. Checked: 61 steps go all the way round.
- VOCAL: THROW THE LAST WORD: WET 30 % (was 100).
- VOCAL: QUIET UNDER, THROW AT THE END: LEVEL 20 % (was 60).

## New in 0.5.4: LEVEL for the throw

- LEVEL, in the drawer with the other THROW AUTO knobs (LEVEL, UNDER, RING, GAP): how loud the thrown ending goes into
  the delay, 0 to 100 %. UNDER is how loud the rest of the phrase goes in. WET still sets both together.
- For a throw that jumps out over the echoes under the phrase: leave WET where the under sounds right and turn LEVEL down.
  Measured: LEVEL at 50 % makes the throw 6.0 dB quieter and leaves the echoes under the phrase where they were (0.0 dB).
- VOCAL: QUIET UNDER, THROW AT THE END now has LEVEL at 60 % (the throw 4.4 dB down; it was 10 dB over the under, now 6).
- A session from before keeps LEVEL at 100 %: nothing changes until the knob is moved.
- CUT is now off when the plugin is first put on a track (it was on in 0.5.3). Presets leave it off.

## New in 0.5.3: LEARN and CUT for THROW AUTO, presets grouped

**Why LEARN.** Listening live, the plugin only knows that a phrase has ended after it has waited through a silence. A short
wait takes a breath for an ending (0.5.1). A long wait answers late and has little of the word left to send (0.5.2: taken
out again). If the plugin has heard the track once, it knows where every phrase ends before it gets there.

**LEARN** (next to THROW, lit in AUTO)
- Click LEARN, play the song through the track, click again or stop the song. While it listens the button counts the
  stretches of sound it has heard (HEARD 37). When it is done it shows the number of phrase ends (15 ENDS).
- It sets GAP by itself: the silences fall into breaths (short) and phrase ends (long), and GAP is put in the empty
  stretch between the two. On the lead vocal sent for testing: 312 ms, 15 phrase ends, no breath among them.
- From then on, with the song running, the last word of each phrase is sent whole and its first echo comes one repeat
  after it, at any delay time. Measured on that vocal: each last word comes back at its own level (within 2.4 dB).
- The last word: from the last clear dip in the level before the end; if there is none (legato singing), the last 0.6 s.
- The map holds times in the song. Learn again when the track is moved or edited. Right-click LEARN to forget it.
- It is saved with the project. With the song stopped, or in a host that gives no position, the plugin listens live.
- A loop is fine: a stretch heard twice is kept once.

**CUT** (next to MORE; on by default in 0.5.3, off from 0.5.4)
- The echoes of a throw stop when the singing starts again: the wet fades out in 20 ms, the delay is emptied, and it is
  back for the next throw. With the map this happens just before the first word; live, as the word is detected.
- Off: the echoes ring on under the next phrase, as before. RING and UNDER work as before.

**Live (no map)**
- The first echo is one repeat after the word again, as in 0.5.1.
- GAP starts at 300 ms (was 120) and goes to 600. Live it is shortened when the repeat is too short for it, so that at
  least 0.15 s of the word is left to send. That is the limit LEARN removes.

**Presets**
- The selector lists one submenu a job: VOCAL (14), DUB (6), GUITAR (8), LEAD (7), KEYS (6), DRUMS (8), AMBIENT (5),
  FX (6), then YOUR OWN. DEFAULT stays at the top. Inside a group the names are short (SLAP, not VOCAL: SLAP); the box
  still shows the whole name.
- The menu text is smaller (14.5 pt, was 17) and the rows closer.

**Checked**: PluginTest ALL OK, with seven new checks for LEARN and CUT (a made-up vocal and a running song); engine fuzz
under the address and undefined-behaviour checkers; the stress tool. Not heard, not run in a DAW, not built on Windows or
macOS. LEARN depends on the host reporting the song position while it plays: that is the first thing to try in the DAW.

## New in 0.5.1: lighter and checked
- **Processor load** (ten seconds of sound, on the machine it was built on): CLEAN 133 ms full / 52 ms ECO (was 394 / 146),
  LOOP 462 / 156 (was 762 / 299), BUCKET 559 / 195 (was 745 / 317). Ten seconds of silence after the echoes have gone: 26 ms.
  How: a pass that has had nothing in it for longer than it can hold goes to sleep; filters that are flat are skipped; the wobble is worked
  out every 16 samples; CLEAR listens only when it is up; the settings are no longer looked up by name on the audio thread.
- **Memory** for sound: 7.9 MB at 48 kHz (was about 20 MB). One pass now holds 2.7 s, so with SWING or RIGHT TIME stretching a 2 s delay
  the longest repeats stop at 2.7 s, and REVERSE works fully up to 1.35 s.
- **UNDO** now goes back one move at a time (it took back everything at once).
- **Checks**: the suite's stress tool (29 tests: bad input, block sizes, bypass, 22 to 192 kHz, mono, random settings, damaged state data,
  transport jumps, the window opening and closing while audio runs, several threads) with a memory checker: no findings.
  `tests/EngineFuzz.cpp`: 10 080 blocks of random settings with INSPECT, ECO and auditions switching, under memory and
  undefined-behaviour checkers: nothing found.

## New in 0.5.0: INSPECT, and the repeats one by one
- **The first six repeats are now separate.** Each has its own level, pan and mute. Repeats 5 and 6 also set the level of everything after
  them (5 for the later odd repeats, 6 for the later even ones).
- **INSPECT** (top left of the strip): stops the delay and keeps the last sound that came in (one repeat time of it).
  - Click a copy: you hear that repeat alone, once. Hold the mouse button: it loops until you let go. Click NOW for the sound itself.
  - Drag a copy up or down for its level (-24 to +12 dB), sideways for its pan. Right-click mutes it. Double-click resets it.
  - Each copy is played at the first repeat's level, so the late ones can be heard; in the mix they are as quiet as REPEATS makes them.
  - Switch INSPECT off and the delay runs again with your changes. They are saved with the project and in your own presets.
  - While INSPECT is on, nothing else comes out of the plugin, not even the dry sound.
- **ECO** (header): the old, lighter engine. No separate repeats and no INSPECT; otherwise the same sound.
  Measured here, ten seconds of sound took 762 ms in the full engine and 299 ms in ECO on LOOP (CLEAN: 394 and 146 ms).
- The wobble and the oversampled saturation were made cheaper; the measurements of the styles did not change.
- Not in INSPECT yet: REVERSE (a copy is always played forwards).

## New in 0.4.0
- **DELTA** (header): hear only the echoes, at the level they have in the mix. Never saved; it switches off when the window closes.
- **? (help)**: off by default. When on, move the mouse over any control to read what it does.
- **Your own presets**: SAVE keeps the current settings under a name; they appear under the factory presets. 61 factory presets now.
- **A / B** with copy, and **UNDO / REDO**. The other of A and B is saved with the project.
- **MOD** (drawer): a slow chorus on the repeats in any style.
- **REVERSE on the beat**: with SYNC on and the song playing, it turns round on the host's grid.
- **Cleaner saturation**: STUDIO, LOOP, BUCKET and ENSEMBLE run their saturation at twice the sample rate.
- The chip styles' repeats now follow the REPEATS knob more closely, and a ringing throw lets go more gently.

## New in 0.3.0: a quiet delay under the vocal, and a throw at the end
THROW AUTO has three knobs in the drawer (they light up only in AUTO):
- **UNDER**: how much still goes to the delay while the phrase is running. 0 % = only the endings are echoed (as before).
- **RING**: how much longer a thrown ending repeats than the rest. It lasts until the next phrase begins, then the repeats go back to normal.
- **GAP**: how long the silence must be before a phrase counts as ended.
THROW TAIL is gone: the ending that is thrown is as long as one repeat time allows.
Start from the preset "VOCAL: QUIET UNDER, THROW AT THE END", then set UNDER for the level while singing and CLEAR for how far those echoes step back.

## New in 0.2.0
- **DUST rebuilt** on the recipe of TARNISH's SAMPLER: 12 bits at 26 kHz with a converter's hard ceiling. It was 8 bits at 12 kHz with loud hiss.
- **Hiss follows the echoes** in every style: it is there while they sound and gone once they have died away.
- **AGE** (0 to 200 %): how worn the machine is. 100 % is the style as tuned, 0 % is nearly new, 200 % is worn out
  (more wobble, hiss and drive, a duller top, fewer bits and a lower rate on RACK and DUST).
- **WET and DRY** are separate levels (WET on the front, DRY in the drawer). **SEND** gives the echoes only at full level, for a send or
  a bus; presets leave it alone.
- **RIGHT TIME** (drawer): the right side's time against the left's, from half to double. Eighth left and dotted eighth right is "x 3/2".
- **TAP**: tap the tempo; the average of up to four gaps becomes the time (and SYNC goes off).
- **REVERSE**: each pass plays what it holds backwards, so the first repeat is backwards, the second forwards again, and so on.
- The echoes can never pass about +3 dBFS, whatever the feedback.

## The window
The strip shows the sound now and six repeats as copies that age the way the style does. Drag a copy sideways for the time and up
or down for the repeats. Copies dim while CLEAR is ducking them. MORE opens the drawer with the detail controls
(swing, feel, accent, width, the loop filters, drive and the THROW timing).

## Checks run here
- `tests/CharTest.cpp` (engine only, no JUCE): response, distortion, hiss, wobble, aliasing and timing of every style.
- `PluginTest` (cmake -DRECALL_TESTS=ON): block sizes, state, bypass, mono, bad input, all presets at three sample rates.

## Not in this build
- The SAUCE link for CLEAR (the sidechain input does that job for now).
- Deleting or renaming your own presets from the window (remove the file from the preset folder for now).
- REVERSE follows the beat only with SYNC on and the host playing; otherwise it runs free.
- FREEZE on BUCKET and ENSEMBLE fades slowly (about 1 dB a second) instead of holding for ever.
- A manual and the website page.

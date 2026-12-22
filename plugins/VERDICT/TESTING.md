# VERDICT 1.0.0: what was checked

1.0.0 is the last test build (0.1.0, below) with the version number changed and an app icon added.

Everything here was measured by test programs on Linux. Nothing was listened to, nothing was run in a DAW, and the
plugin has not been built on Windows or macOS yet (the workflow in `ci/` does that and runs the plugin checks there).

## How to run the checks

    # the cutting engine and the analysis alone (no JUCE needed)
    g++ -O2 -std=c++17 tests/CutTest.cpp -o CutTest && ./CutTest
    g++ -O2 -std=c++17 tests/BalanceTest.cpp -o BalanceTest && ./BalanceTest
    g++ -O2 -std=c++17 tests/ToneReal.cpp -o ToneReal && ./ToneReal song.wav 75 0 0 0      # line, EASE, LIFT, TILT (%)
    g++ -O2 -std=c++17 tests/CutReal.cpp -o CutReal && ./CutReal song.wav 6389 60 6 2      # hz, Q, dB, mode ...
    g++ -O2 -std=c++17 tests/RealCheck.cpp -o RealCheck && ./RealCheck song.wav mix        # what the analysis finds
    g++ -O2 -std=c++17 tests/AnalysisLab.cpp -o Lab                                        # generated songs with planted resonances

    # the plugin (hearing the song, the bounce, the cuts, the saved project, the window)
    cmake -B build -DCMAKE_BUILD_TYPE=Release -DVERDICT_TESTS=ON
    cmake --build build --target PluginTest Shot
    build/PluginTest_artefacts/Release/PluginTest
    build/Shot_artefacts/Release/Shot <folder>        # pictures of the real window

## The cutting engine (tests/CutTest.cpp): 15 checks, all pass (also with ASan + UBSan)

The engine adds no latency. A cut is the input minus a share of one band of it, so nothing can sound before its cause.

- **Nothing on:** the output is the input, bit for bit. The same for cuts outside their part of the song.
- **Depth is exact:** a 6 dB cut at 1 kHz takes 6.00 dB there, 0.05 dB an octave below, 0.04 dB an octave above.
- **No pre-ringing:** a click through four open cuts (80 Hz, 400 Hz, 3 kHz, 8 kHz): no sample changes before the
  click, and the click's peak sample stays where it was. What the cuts leave behind the click is 25.4 dB under it in
  all, and below -60 dB after 18.8 ms.
- **Low-end timing:** with a 4 dB cut at 80 Hz no frequency from 30 to 200 Hz is turned by more than 12.8 degrees
  (0.47 ms at most). Bass-heavy noise lines up with itself at a shift of 0 samples.
- **Low-end limits:** three cuts asked for 12 dB and Q 20 at 60, 90 and 120 Hz are held to Q 8 and 6 dB between them;
  bass-heavy noise loses 0.23 dB in all. (Below 150 Hz: 4 dB a cut, 6 dB together, Q 8 at most.)
- **No wobble on bass:** a cut working on a swelling 100 Hz tone adds no new tone 20 Hz or more away (-192 dB); the
  60 Hz beside it moves 0.04 dB.
- **Stereo:** a tone ten times louder on the left: both sides are cut alike (4.00 and 4.00 dB).
- **When it rings:** plain noise is left alone (0.01 dB); the same noise with a 10 dB resonance is cut 4.2 dB.
- **Tail only:** the first 5 ms of each hit change by -50 dB of themselves; the ring after it is down 13.4 dB.
- **Parts of the song:** a cut that belongs to 0:02-0:04: 0.000 dB before, 6.00 dB inside, 0.000 dB after.
- **Follow:** the cut moves to 3105 Hz for a whistle at 3100 Hz and takes 8.8 dB of it (0.2 dB without follow).
- **Hear what is removed** is input minus output (error 3e-8). **Bypass, level-matched** is within 0.01 dB.
- **Sample peaks:** over 24 generated drum loops and mixes with three cuts each the peak never rises.
- **CPU:** sixteen cuts at once use about 3 % of one core at 48 kHz.

### On real recordings (tests/CutReal.cpp)

- Drum bus, three cuts (220 Hz tail only, 900 Hz and 3.5 kHz when they ring): without the peak guard the sample peak
  would rise 0.13 dB. With it: +0.07 dB the first time through, +0.00 dB the second time (the output is turned down
  0.13 dB). Level change 0.13 dB.
- A finished, loud master (270 s), six steady 6 dB cuts between 5 and 10.6 kHz: without the guard +0.59 dB; with it
  +0.25 dB the first time through, +0.00 dB the second time. Level change 0.56 dB.

So: the first time a song plays after the cuts have changed, a peak can still be a few tenths of a dB higher than the
input's. From the second time on (and in a saved project) it is not.

## The balance stage (tests/BalanceTest.cpp): 16 checks, all pass (also with ASan + UBSan, apart from the CPU limit)

Eighteen minimum-phase bells half an octave apart, in series, after the cuts and before the peak guard. No latency.

- **Nothing asked:** no verdicts and the controls at rest, BALANCE off, or VERDICTS at 0 %: output identical to the bit.
- **A move does what it says:** a verdict of -3 dB at 2 kHz, one octave wide, takes 2.68 dB at 2 kHz, 0.47 dB an
  octave above, 0.01 dB at 8.5 kHz, 0.000 dB below 150 Hz. The curve the window draws equals the measured change.
- **No pre-ringing:** a click through four moves (+-3 dB at 300 Hz, 1, 3 and 8 kHz): no sample changes before it and
  its peak stays where it was; what follows is 13.9 dB under the click and below -60 dB after 2.3 ms.
- **Low end kept:** with KEEP LOW END on, a verdict of -3 dB at 80 Hz plus full tilt, EASE and LIFT at 100 %:
  30-60 Hz moves 0.007 dB, 60-120 Hz 0.03 dB, and the low end lines up with the input at a shift of 0 samples.
  Switched off, a verdict of -4 dB at 80 Hz is held to about 1.4 dB.
- **Movement adds nothing beside a bass note:** EASE and LIFT at 100 % on a 100 Hz tone under a swelling 1 kHz tone:
  nothing new within 60-160 Hz (-53 dB, the same as the input).
- **EASE and LIFT:** even (pink) noise moves 0.21 dB at most. A 6 dB lump at 1 kHz: EASE takes 0.74 dB of it and
  brings a 6 dB hole at 4 kHz up 0.66 dB. LIFT alone gives the hole back 0.40 dB. LIFT on near-silence lifts nothing.
  Both hold the level: what they add in all is taken off the whole with one gain.
- **TILT at +100 %:** +1.6 dB at 8 kHz, 0.0 dB at 1 kHz, -1.2 dB at 230 Hz. Four -6 dB verdicts piled on one band at
  150 % are held to 3.7 dB.
- **A verdict for 0:04-0:08:** untouched to the bit before, 2.68 dB inside, 0.00 dB after; without a song position it
  stays out.
- **Stereo:** one side ten times louder, both sides get the same gains. Blocks of 512 and 64 give the same output.
- **Peaks:** a +3 dB lift at 3 kHz with full bright tilt raises the peak 1.37 dB; with the guard 0.11 dB the first
  time through and 0.00 dB the second (the output turned down 1.37 dB).
- **CPU:** everything on, about 2 % of one core at 48 kHz. Four sample rates with +120 dB bursts: always finite.

### The verdicts on the tone (Source/VerdictTone.h)

- The tonal curve is made the way VITALS makes it (same tables, tilt and levelling). An independent re-make of
  VITALS' method in Python agrees with VERDICT's reading of the finished mix within about 1 dB in every third octave.
- The peak map is VITALS' PEAKMAP, read over the whole song at its song positions.
- How sure a tone verdict is comes from rules, not from listening tests. A part that differs from the rest of the
  song is never rated above 50 %. Parts more than 10 dB under the loudest (breakdowns) are not judged.

### On the finished mix (tests/ToneReal.cpp)

- Found: TOO MUCH 5k-12k Hz (4.8 dB above the tonal balance range through all of the song, 99 %); ALREADY LIMITED (a note);
  LOW END DRIVES THE PEAKS (59 %, below the line); one part verdict at 33 %.
- The one move made (-2.4 dB around 9 kHz): -0.9 dB at 4 kHz, -2.0 dB at 8 kHz, -2.1 dB at 10 kHz, 0.00 dB below
  1 kHz. Level -0.05 dB. Peak +0.08 dB without the guard, +0.00 dB the second time through.
- EASE and LIFT were re-tuned so that the top end opens the way Gullfoss opened it on this mix (measured from the
  bounces; one song, so a starting point). Without verdict moves:

  | band        | EASE 100 % | Gullfoss Tame 30 | LIFT 100 % | Gullfoss Recover 30 |
  |-------------|-----------|------------------|-----------|---------------------|
  | 0.6-1.2 kHz | +0.3..0.7 | +0.86            | +0.2..0.4 | +0.44               |
  | 1.2-2.4 kHz | +0.8..1.2 | +1.17            | +0.6..1.1 | +1.05               |
  | 2.4-4 kHz   | +1.2..1.3 | +1.26            | +1.1..1.2 | +1.21               |
  | 4-6 kHz     | +1.2      | +1.26            | +0.9..1.1 | +0.98               |
  | 6-8 kHz     | +1.0..1.1 | +1.21            | +0.6..0.7 | +0.64               |
  | 8-12 kHz    | +0.9..1.1 | +1.09            | +0.5..0.6 | +0.58               |
  | 60-150 Hz   | -0.03..-0.2 | -0.65          | -0.06     | -0.19               |

  Level: +0.02 dB (EASE), 0.00 dB (LIFT). Sample peak without the guard: +1.69 dB (EASE), +1.20 dB (LIFT), +2.85 dB
  (both); the guard turns the output down by that much from the second pass on. Gullfoss Tame 30: +2.35 dB.
- With the verdict move as well (line 75 %, EASE and LIFT 100 %): +2.2 dB at 2.5 kHz falling to -0.5 dB at 8-10 kHz.

## The plugin (tests/PluginTest.cpp): 43 checks, all pass

- Reports no latency and no tail. Before anything is heard the output is the input, bit for bit.
- A generated 60 s song with planted resonances, played through the plugin in 512-sample blocks with a host
  playhead: the same 12 exhibits as the analysis used directly; 2 pass the line and are cut, 10 are left alone.
- The cut bands are lower (8.7 kHz by 1.5 dB, 4.3 kHz by 8.9 dB, measured in a band 4 % wide); the bands of the
  exhibits left alone move 0.01 dB at most; the low end around 60 Hz moves 0.003 dB.
- Moving the line changes what is cut; the user's own ON or OFF for an exhibit overrules the line.
- Hear what is removed plays only the difference; bypass is within 0.001 dB of the result's loudness.
- Saved and reopened: the exhibits are back without hearing the song again, and the sound is the same from two
  seconds in (largest difference -162 dBFS). A | B and back keeps the exhibits.
- A dropped bounce (file at 48 kHz, plugin at 44.1 kHz) gives the same 12 exhibits. A file that cannot be read
  changes nothing.
- The song heard second half first, then the first half, then stop: listening ends by itself; 11 of 12 exhibits.
- 4,900 blocks at five sample rates and five block sizes with NaN, infinity, silence, +120 dB, position jumps and
  every control moving: every output sample finite. 300 damaged saved states: no crash.
- The balance stage: the verdicts on the tone heard through the host equal the direct analysis; with every move
  refused the output is the input to the bit; one move switched on moves its band and not the low end; BALANCE off is
  identical again; saved and reopened it sounds the same; EASE, LIFT and TILT leave the low end within 0.04 dB.
- Several verdicts at once: a click, a Shift-click two cards further and CUT sets three exhibits; a Ctrl-click takes
  one out again. The same in all three views; Ctrl+A selects all.
- The view left open is the one the window opens in again, also in a saved project.
- Mono gives the same result as stereo with equal sides.
- The window opens at 1120 x 760; 1,500 clicks anywhere at many sizes with sound running: no crash.

## pluginval and the suite's stress tool

- pluginval, strictness 10, on the built VST3 (Linux): SUCCESS, all 25 groups.
- Stress tool (the suite's `tools/stress`, with AddressSanitizer): 29 ok, 0 findings, no memory
  findings: NaN and infinity in, blocks of 1 to 20,000 samples, 22 to 192 kHz, mono, 60 rounds of random settings,
  damaged states, transport jumps, the window opening and closing while audio runs on its own thread.

## The analysis: how sure is it?

Measured on 224 generated pieces it had not seen, with the line at 75 % (which means 60 % above 4 kHz, 75 % from
1 to 4 kHz, 82 % from 200 Hz to 1 kHz, 87 % below 200 Hz):

| range         | planted | found | false finds |
|---------------|---------|-------|-------------|
| below 200 Hz  | 40      | 5 %   | 0           |
| 200 Hz-1 kHz  | 95      | 28 %  | 0           |
| 1-4 kHz       | 57      | 35 %  | 4           |
| 4-12 kHz      | 87      | 56 %  | 5           |

That is the intended shape: it would sooner miss a resonance than cut a note, most of all in the low end.

On real recordings (a dry vocal, a bass bus, a drum bus, an unmixed song, one finished mix): nothing passes the line.
In the finished mix the strongest candidates up high are 6389 Hz (56 %), 10604 Hz (36 %), 5553 Hz (31 %) and
4979 Hz (25 %); an independent spectrum confirms thin, steady tones there.

## Known limits of 0.1.0

- The confidence figures are fitted on generated material only. They have not been checked against what a person
  hears as ringing in real music.
- A bounce must start where the song starts (position 0). It is not lined up automatically.
- If the song is changed after it was heard, the plugin does not notice. Hear it again.
- FOLLOW rides the nearest tone within 120 cents. It does not track the pitch of a voice.
- Tonal balance is modelled on the EDM range. For other music the range verdicts do not apply; the track type FULL MIX
  switches them on. How sure they are is a rule, not fitted to listening.
- On an already limited master any tone move raises sample peaks; the peak guard then costs level.
- At most 16 cuts and 12 tone moves at once. No user presets yet; the track type sets how the analysis listens.
- The lettering is Inter and JetBrains Mono (the mockup used IBM Plex).

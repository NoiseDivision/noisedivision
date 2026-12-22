# TARE 1.0.0: what was checked

1.0.0 is the test build 0.1.1 (below) with the version number changed and an app icon added.

Everything here was measured by test programs on Linux. Nothing was listened to, nothing was run in a DAW, and the
plugin has not been built on Windows or macOS yet (the workflow in `ci/` does that and runs the plugin checks there).

## How to run the checks

    # the engine alone (no JUCE needed)
    g++ -O2 -std=c++17 tests/EngineTest.cpp -o EngineTest && ./EngineTest
    g++ -O1 -g -std=c++17 -fsanitize=address,undefined tests/EngineFuzz.cpp -o EngineFuzz && ./EngineFuzz

    # the plugin (processor, state, TARE, MATCH PAIR, FLIP CHECK, the window)
    cmake -B build -DCMAKE_BUILD_TYPE=Release -DTARE_TESTS=ON
    cmake --build build --target PluginTest Shot
    build/PluginTest_artefacts/Release/PluginTest
    build/Shot_artefacts/Release/Shot <folder>        # light.png and dark.png of the real window

## Engine (tests/EngineTest.cpp): 19 checks, all pass (GCC and Clang; also with ASan + UBSan)

- Default settings: the output is bit-identical to the input at 5 sample rates and 5 block sizes.
- TRIM and GAIN are exact; polarity, swap, mono and mute do what they say.
- BALANCE and STEREO PAN laws; WIDTH 0 % is mono, 200 % doubles the side.
- DELAY is exact to the sample.
- LOW CUT and HIGH CUT are -3.01 dB at the set frequency.
- BASS MONO: the side signal is -48 dB at 30 Hz. With left and right bass opposed, SUM loses it (-25 dB), ALIGNED
  keeps it (0.00 dB); a quarter turn apart, ALIGNED loses 0.14 dB.
- The scale: LUFS, VU and PEAK read a -18.0 tone within 0.017 dB at 44.1, 48 and 96 kHz.
- TARE's listener: gated loudness of a test programme within 0.2 dB of the reference figure.
- FLIP CHECK finds a flipped, late copy (the flip and the lag).
- Switching a stage on or off while a tone plays: the largest step is 0.0037 (the tone's own largest step is 0.0018).
- The same output whatever the block size.

## Engine fuzz (tests/EngineFuzz.cpp), with ASan + UBSan

9,000 blocks of random length at six sample rates (22.05 to 192 kHz), settings changed every third block, fed with
silence, noise, full-scale clicks, opposed DC and near-silence: 0 values not finite, no memory findings.
Processor time at 48 kHz: 0.26 % of one core with everything on, 0.11 % with nothing on (that is the meters).

## Changed in 0.1.1 (after the first test in a DAW)

- TARGET sits above the TARE button, framed in the accent colour and nearly as large.
- TARE pressed again puts TRIM back to 0 dB first and weighs the track as it comes in (0.3 s after the reset, so the
  change has settled). Measured: the scale reads -30.0 LUFS while it listens to a -30 LUFS track that had +12 dB of
  TRIM; the same track gives the same TRIM again; a track 6 dB louder gets 6 dB less. UNDO brings the TRIM from
  before back in one step. With nothing playing the old TRIM is put back.
- IN PHASE is a real spirit level: the bubble sits between two marks in the middle when left and right agree (+1),
  moves out as they agree less, and reaches the end when they cancel (-1). It leans to the louder side.
  The middle is +0.9 and up.
- The bottom rows line up with their cards: TRIM IN left and GAIN OUT right; LOW CUT left, HIGH CUT in the middle, DELAY right.
- pluginval, strictness 10, rerun on the Linux VST3: SUCCESS. The stress tool was not rerun for these changes.

## Plugin (tests/PluginTest.cpp): 30 checks, all pass

- Default: bit-identical at 44.1, 48 and 96 kHz, blocks of 32 to 2048, latency 0.
- State: every setting comes back; MONITOR, DIM and HEAR are never saved; damaged state data is ignored.
- Host bypass gives the untouched sound.
- DELAY -5 ms: 240 samples of latency reported and nothing delayed inside (the DAW moves the track earlier);
  DELAY +3 ms: 144 samples later, no latency reported.
- TARE: a track at -30 LUFS with target -18 gets TRIM +12.0 dB and then reads -18.0; a second TARE changes nothing;
  UNDO takes it back; PEAK mode works; silence leaves TRIM alone; a very quiet track stays inside TRIM's range;
  stopping the song ends the listening.
- MATCH PAIR: a chain that loses 5 dB is given 5.00 dB back; HOLD freezes it; the held gain is saved; a pair
  number with no partner says so; off means no gain.
- FLIP CHECK: a flipped track 61 samples behind is found; APPLY flips and sets DELAY; then nothing more to gain.
- 13 presets: none touches TRIM, GAIN or MATCH PAIR.
- A | B, mono tracks, mono in / stereo out, NaN and infinity coming in, blocks bigger than announced, MUTE ON STOP.
- The window: 960 x 668, light and dark, help; closing it switches MONITOR, DIM and FLIP CHECK's listening off.

## The suite's stress test (tools/stress, AddressSanitizer on): 28 ok, 1 finding that is by design

No memory findings, including with the window opening and closing while audio runs on another thread.
The one finding is the latency test: with a negative DELAY, TARE reports latency and delays nothing itself, which
is how the DAW gets to move the track earlier. The tool expects the sound to be as late as the reported latency.

## pluginval (the Linux VST3, strictness level 10, the highest): SUCCESS

All of its test groups completed with no failures: scanning, cold and warm opening, plugin info, programs, the
window, opening the window while audio runs, audio processing, state and state restoration, automation, parameter
fuzzing and thread safety, bus layouts, and the VST3 validator. (Its auval group only does anything on a Mac.)

## Not done

- Not listened to. Not loaded in any DAW (FL Studio, Ableton, Logic...).
- Not built on Windows or macOS; the AU has never been built.
- MATCH PAIR only works between instances in the same process; DAWs that run plugins in separate processes
  (for example Bitwig's sandbox modes) will show "no partner".

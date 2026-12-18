# Measuring AZIMOTH's CPU on your computer

Two parts. A gives clean, comparable numbers; B shows how it behaves in a real FL Studio session. Either alone is useful.

## A. AzBench (no Visual Studio needed)

1. Put `ci/azimoth-bench.yml` (from the AZIMOTH zip) into the website repo as `.github/workflows/azimoth-bench.yml`,
   and AZIMOTH's `plugin` folder into the repo as `plugins/AZIMOTH/`. Push.
   (It's a separate workflow: it doesn't touch the website, the releases or the other plugins' builds.)
2. On GitHub: Actions tab -> "AZIMOTH CPU bench" -> Run workflow. It takes about 15-25 minutes.
3. On the finished run's page, under Artifacts, download `AzBench-Windows`. Unzip it.
4. Close FL Studio and other heavy programs. Double-click `RUN-BENCH.bat`. It runs for 3-5 minutes and opens the folder.
5. Send the `AZIMOTH-bench-<your PC>.txt` it wrote.

The run's page also shows GitHub's own Windows and Mac results (shared cloud machines: a rough extra data point).
If Windows warns about an unknown program, choose "More info" -> "Run anyway" (it isn't signed).

What it measures (48 kHz, 256-sample blocks, one core): HALL and small ROOM, ECO, EARLY on every track plus one TAIL bus,
DRY placement, SPEAKERS, MICS (ORTF, DECCA TREE, DECCA + OUTRIGGERS + AMBIENT), a shaped room, PLATE, SWELL, CLASSIC,
16 / 32 / 64 linked tracks and 7.1.4. "% core/track" is one copy's share of one core; "tracks/core" how many one core
runs with nothing else on it.

## B. In FL Studio

Set-up: a drum or vocal loop on 8 mixer tracks, AZIMOTH on each, all on ROOM 1, PLACE, HEADPHONES, preset INIT (HALL).
Note your buffer size (Options -> Audio settings) and CPU model (Help -> About).

For each row, play the loop, then note AZIMOTH's own CPU readout (next to ECO; one copy's share of one core), FL's CPU
meter at the top, and whether playback crackles.

| Setting | Tracks | AZIMOTH readout (%) | FL CPU (%) | Crackles? |
| --- | --- | --- | --- | --- |
| HALL, ROOM | 8 | | | |
| HALL, ROOM | 16 | | | |
| HALL, ROOM | 32 | | | |
| HALL, ROOM, ECO on every track | 32 | | | |
| EARLY on every track + one AZIMOTH set to TAIL on a send | 32 | | | |
| EARLY + ECO + one TAIL send | 32 | | | |
| DRY on every track | 32 | | | |
| ROOM mode (small room) | 16 | | | |
| MICS, preset MICS · LONDON SCORING ROOM (tree + outriggers + ambient) | 8 | | | |
| MICS, same preset | 16 | | | |
| CLASSIC HALL on one send, tracks dry | 1 | | | |

Also useful: the highest track count that plays cleanly in your normal setting, and your buffer size.

## Reference: this project's cloud test machine (slow 2.3 GHz virtual Xeon)

See `AZIMOTH-bench-cloud.txt` beside this file. A typical desktop CPU should be about 1.5-2.5 times faster per core.

## Changes after the first results (18 Dec 2026)
- **FL Studio freezing past ~14 linked tracks**: not the audio. Every linked copy checks the shared room 30 times a second, and FL hands a changed value back a hair off. That counted as a new change, so the copies republished and readopted the room endlessly, about 120 parameter updates per copy each time, plus a room rebuild. Fixed: small differences no longer count, only parameters that really differ are sent to the host, and the room's settings are rounded before comparing. In a test with 16 linked copies and FL-style echoes, one change used to cause 227 republishes in a second; now it causes 1.
- **Early reflections ~20–34 % cheaper per track** (same sound: old and new renders differ only at float rounding, 134+ dB down). Each reflection now runs over a whole 64-sample segment at once. A reflection that isn't moving takes a fast path, and the room's geometry isn't recalculated while nothing moves. Per-second instruction counts, one track, old -> new:

| Scenario | old | new | |
|---|---|---|---|
| HALL, headphones | 748 M | 531 M | -29 % |
| HALL, ECO | 471 M | 382 M | -19 % |
| HALL, speakers | 653 M | 479 M | -27 % |
| MICS ORTF | 822 M | 613 M | -25 % |
| MICS DECCA TREE | 1016 M | 776 M | -24 % |
| DECCA + OUTRIGGERS + AMBIENT | 1347 M | 1047 M | -22 % |
| CLASSIC HALL | 1017 M | 671 M | -34 % |
| PLATE | 143 M | 137 M | -4 % |

- `AzBench only N [tracks] [seconds]` runs one scenario of the table on its own (for a profiler).

- **FL Studio crashing with 14 windows open**: every open AZIMOTH window drew its moving views 30 times a second, at about 14 ms of software drawing a frame. FL draws all plugin windows on one GUI thread, so 7 or more open windows saturated it. Fixed:
  - The still parts (the stage's room, rings and labels; the backdrop gradient; the EQ's sky and grid) are drawn once and cached. The stage's own draw went from 7.6 ms to 0.9 ms, and the backdrop from 9.2 ms to 1.7 ms.
  - Only the window in use (the last one hovered or clicked) animates at 30 Hz. The other open windows update about 3 times a second. With one or two windows open, nothing changes.
  - A view inside a closed panel (the big EQ view when it's shut) no longer runs its analysers.
  - Offscreen test with every window's audio on one thread, message thread busy (including about 15 % of the test's own waiting): 14 windows 100 % -> 64 %, frames late by 277 ms -> 13 ms on average. 24 windows: 74 %.
- **ECO follows the room**: ECO on any linked track switches every track in that room (the whole session in one click). User presets don't save it.
- `AZ_MANY=14 AzHost` runs that many-windows test (`AZ_PAINTPROF=1`: cost per part, `AZ_MOVE=1`: tracks move now and then).


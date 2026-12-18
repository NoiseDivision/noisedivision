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

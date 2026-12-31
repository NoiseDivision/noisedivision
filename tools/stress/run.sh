#!/bin/bash
# Runs the stress test:  bash tools/stress/run.sh <build folder> [plugin ...]     (no plugin named: all of them)
# Each test runs on its own, so one failure doesn't hide the rest. A line starting with BUG or MEMORY is a finding.
#   default    6 s of music at the default settings; silence in; CPU for silence against music
#   nan        one NaN and one infinite sample in: is the output finite again afterwards?
#   blocks     blocks of 1 and 333 samples, blocks larger than the host announced, 512 against 64 (the same output?)
#   bypass     bypassed by the host: the dry sound, as late as the reported latency (bypass2: at 40 random settings)
#   rates      22 to 192 kHz; prepared and released again and again; reset()
#   mono       a mono track
#   fuzz       60 rounds of random settings (all lowest, all highest, random); the state saved and loaded; damaged state data
#   big        random settings with blocks larger than announced
#   latency    the reported latency against the measured delay, at 40 settings
#   transport  tempo 0 to 999, jumps, a position before zero, stop and start
#   editor     the window opened, painted and closed while audio runs
#   principles (only when asked: TESTS=principles) level, true peak, side in the lows, mono fold-down, width at the top,
#              50 Hz THD and DC at the defaults; PRINCIPLE = DC, side made in the lows, mono loss made, overs above 0 dBTP
#   phase      (only when asked: TESTS=phase) the headroom lost to phase at the default settings: the plugin's measured response
#              against the same curve in linear phase, on a kick, kick + bass, a saw bass and music; PHASE above 0.5 dB
#   prering    (only when asked: TESTS=prering) sound before a hit (kick, snare, hat, click), lined up by the latency; PRE above -40 dB
#   threads    audio on its own thread while the window opens and closes, knobs move and states are saved and loaded
#              (VITALS is left out: fed faster than real time its analysis never catches up)
# Three findings are by design: TARE's negative DELAY reports latency (that is how it moves a track earlier); TRANSPLANT never saves HEAR ON (a loaded project always hears the studio), and AZIMOTH's
# sound is later than its reported latency by the time it takes to travel its distance. And two latency readings are
# the nature of the effect: SPOTLIGHT's TUNE on noise (no pitch to follow), TARNISH's DRIFT (0.1 ms while it works).
B=${1:?the build folder}; shift
P=${@:-alloy azimoth bassyncer chainr flashover hazmat masterfuse merge peakslayer sauce shear snapline solid spectrakill spotlight tarnish transplant vitals quench brunt recall tare verdict stitch alligater waver tminus backdraft}
export ASAN_OPTIONS=detect_leaks=0:halt_on_error=0
mkdir -p "$B/logs"
for p in $P; do
  : > "$B/logs/$p.log"
  for t in ${TESTS:-default nan blocks bypass bypass2 rates mono fuzz big latency transport editor threads}; do
    [ "$p" = vitals ] && [ "$t" = threads ] && continue
    echo "## $t" >> "$B/logs/$p.log"
    timeout 900 "$B/bin/${p}_stress" $t > "$B/logs/$p.$t.out" 2> "$B/logs/$p.$t.err"; rc=$?
    grep -v "^done:" "$B/logs/$p.$t.out" >> "$B/logs/$p.log"
    [ $rc -ne 0 ] && echo "STOPPED rc=$rc in '$t' (124 = ran out of time)" >> "$B/logs/$p.log"
    grep -E "^SUMMARY: AddressSanitizer" "$B/logs/$p.$t.err" | sed -E 's/\(BuildId[^)]*\)//' | sort | uniq -c | sed 's/^/MEMORY /' | cut -c1-260 >> "$B/logs/$p.log"
  done
  echo "$p: $(grep -c '^ok ' "$B/logs/$p.log") ok, $(grep -c '^BUG\|^MEMORY\|^STOPPED\|^PHASE\|^PRINCIPLE\|^PRE ' "$B/logs/$p.log") finding(s)"
done

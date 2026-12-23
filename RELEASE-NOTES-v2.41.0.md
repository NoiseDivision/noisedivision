# Noise Division v2.41.0

VERDICT 1.1: set your own depth for any cut you switch ON, and very large host blocks are now cut like any other.

## VERDICT 1.1.0
- **DEPTH for each cut.** An exhibit set to CUT: ON gets a DEPTH box: the most that cut takes away. Drag up or down (Alt: finer), double-click to type it, Ctrl-click (Cmd on a Mac) for the verdict's own depth. It goes from 0.5 dB up to the limit for that frequency (12 dB up high, less in the low end). It's kept with the project, when the line moves and when the song is heard again. With CUT: AUTO the verdict's own depth is used again, and your depth comes back when you set it ON.
- **Fix: very large host blocks.** A block bigger than VERDICT had prepared for (over 4,096 samples when the host announced 512) passed through with no cuts. It's now taken in pieces and gives the same samples as small blocks.
- **Old projects** open as before: no exhibit has its own depth until you set one.

## Website
- VERDICT's page and manual: DEPTH, and a tip for a cut that is right but too deep.

## How it was checked
- plugins/VERDICT/tests/PluginTest: all checks pass. New among them:
  - The cut's own meter shows 1.0 dB taken when DEPTH is 1 dB and 8.0 dB when it's 8.
  - A typed depth past the limit stops at the limit.
  - The depth survives saving the project and moving the line.
  - AUTO uses the verdict's depth and ON brings yours back.
  - A 48,000-sample block gives the same samples as 512-sample blocks.
  - The random test (4,900 blocks with NaN, extreme levels and every control moving, now DEPTH too) stays finite.
- pluginval at strictness 10 on the Linux VST3: SUCCESS. tools/stress (ASan): VERDICT 29 of 29 ok, no findings.

Not checked: VERDICT 1.1 in a DAW, on Windows or a Mac. The cuts were measured, not listened to.

## Push order
Main was pushed first. The tag v2.41.0 was made on main from github.com (Releases, Draft a new release), which starts the release build.

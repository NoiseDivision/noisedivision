# Noise Division v2.40.0

ALLOY 1.1: FIND now uses VERDICT's analysis and shows how sure it is of each mark, a notch can cut only when its frequency rings, and two guards keep the peaks and the low end where they were.

## ALLOY 1.1.0
- **FIND with VERDICT's analysis.** It listens to ALLOY's input (before the EQ, so a notch it sets doesn't hide what it found) and marks up to six frequencies that ring, each with how sure it is: solid when it's sure enough to cut, faint when it's worth a listen, nothing below 30%. The marks stay while FIND is on and get surer the longer it listens (up to 12 minutes of sound); silence isn't counted. FIND off clears them.
- **Notches that cut only when they ring.** Clicking a mark sets a notch at VERDICT's suggested width and depth that opens only while that frequency stands above its neighbours (VERDICT's WHEN IT RINGS cutter, listening to the middle, cutting middle and sides alike). Right-click any notch to switch it. It's drawn as a hollow dot, and the curve shows how deep it cuts right now. A boost is always static.
- **PEAK GUARD** (on in a new ALLOY): the output's peaks no higher than the input's. ALLOY learns the loudest peak in (after INPUT) and out (before OUTPUT) and turns the sound down by the difference: one steady trim, down to −12 dB at most, kept with the project. Not a limiter: nothing is reshaped or delayed. The screen shows the trim.
- **LOW GUARD** (on in a new ALLOY): below 150 Hz, no linear phase (no delay, no ringing before the kick), no bass boost on the sides (a SIDE cut, which makes the low end more mono, still works), and notches at most Q 8, 4 dB each and 6 dB together. Held switches are shown dimmed.
- **Presets:** with LOW GUARD the low band is minimum phase, so the 18 presets that had LIN on LOW no longer do (their low mids stay LIN). LIN · MONO LOW END is now MIX BUS · MONO LOW END (M/S).
- **Old projects:** a project from ALLOY 1.0 opens with both guards off and its notches static, so it sounds as it did.

## VERDICT
- Its cutting engine has an option for mid/side input (off in VERDICT, which is unchanged); ALLOY shares the file.

## Website
- ALLOY's page, manual and share image: the new FIND, ring notches and guards; a FIND picture in the gallery; new pictures of the window and a new overview. LIN text and tips updated for LOW GUARD.

## How it was checked
- plugins/ALLOY/tests/PluginTest: 33 checks, all pass. Among them: FIND heard through ALLOY gives the same finds and confidences as VERDICT's own analysis; a ring notch cuts 8.3 dB of a 2 kHz ring and 0.15 dB of plain noise; PEAK GUARD holds a +12 dB boost's peaks to the input's (−0.06 dB); LOW GUARD holds a side bass boost (0.00 dB, 10.4 dB without) and leaves a MID move bit for bit; all 45 presets as designed with LOW GUARD on; a 1.0 project opens with the guards off.
- With the guards off and no ring notch, ALLOY 1.1's engine gives the same samples as 1.0.1, bit for bit, at 40 random settings without LIN. (With LIN, two engines of the same version also differ offline, because the convolution loads its filter on a background thread.)
- VERDICT's cutting and balance checks: all pass with the shared file.
- pluginval at strictness 10 on the Linux VST3: SUCCESS. tools/stress (ASan): ALLOY 29 of 29 ok, no findings.

Not checked: ALLOY 1.1 in a DAW, on Windows or a Mac. The cuts and the guard were measured, not listened to.

## Push order
A plugin update: the release branch first, the tag v2.40.0 on it, then main once the release build is green.

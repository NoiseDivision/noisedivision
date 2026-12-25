# Noise Division v2.45.0

## VITALS 1.5.0
- **The TREE shape in STEREO WIDTH.** A dashed line beside yours (and the reference's): the width each 1/3 octave would have with TARE's TREE applied to your track. Your own width in the mids (500 Hz to 2 kHz, where TREE leaves it as it is) is the measure, so it shows the shape at your width, not someone else's. For a track that is 20 % in the sides through the mids, the line runs about 6 % at 40 Hz, 27 % at 250 Hz, 20 % at 1 kHz, 29 % at 4 kHz and 2 % at 16 kHz. It can be hidden in the module's menu.

## TRANSPLANT 1.10.0
- **TREE for the side.** With EDM BALANCE and MID/SIDE, the side never had anything to match: without a reference it got no curve. A new **TREE** switch beside MID and SIDE steers each band's side towards the same TREE shape, at your own width in the mids: open low mids, the mids as they are, open upper mids, a closed top. Under 120 Hz the side is left alone, as always. Off by default, so existing sessions sound the same.

## AZIMOTH 1.1.0
- **TREE for the reverb.** A TREE switch with an amount knob, between MONO < and WIDTH. It shapes the reverb's width like TARE's TREE: the low mids opened (about 120 %), the upper mids opened (about 125 %), the top above 10 kHz closed (about 25 %), the mids as they are; MONO < still looks after the lows. Only the reverb's sides change, so the dry sound and the reverb's mono sum stay exactly as they were. No latency, nothing before the hits.
- **Why:** a reverb is widest at the top, and a wide, fizzy top in the tail can smear on phones and laptop speakers and wash a mix out, while the low and upper mids are where a room feels big. TREE keeps the space where it counts and the top focused.
- **No phase floor here, unlike TARE.** A reverb's left and right are unrelated by nature, and measured on a CLASSIC tail they were already a little opposed in the mids (−0.38 at 1 kHz). A floor of −0.3 narrowed the mids by 1.3 dB and blocked the opening, so TREE on a reverb applies the shape as set.
- **Off in every preset**, and off when a factory or user preset is loaded, so every preset sounds as it did. It is up to you.

## Build
- AZIMOTH's CLAP build fetched clap-juce-extensions as a shallow clone pinned to a commit. When that library got newer commits, the pinned one was no longer in the shallow clone and the Windows and macOS builds failed before compiling. It now fetches the full history and stays on the same pinned commit, so the CLAP plugin is built from exactly the same library as before.

## Website
- AZIMOTH: TREE and why you would use it, on its page and in its manual.
- VITALS and TRANSPLANT: the TREE shape on their pages and in their manuals.

## How it was checked
- **TRANSPLANT's side curve**, with its own curve functions: on a side 10 dB under the mid everywhere, the correction is +1.57 dB at 212 Hz, 0.00 dB at 1 kHz, +1.92 dB at 4.5 kHz, −8.45 dB at 12 kHz and −12.05 dB at 16 kHz, where TREE asks for +1.58, 0.00, +1.94, −8.45 and −12.04 dB. The default RANGE (12 dB) holds the whole shape.
- **VITALS' TREE line**, worked out the same way as the module draws it (the numbers above).
- **AZIMOTH's host test** (tests/HostTest): 123 of 123 pass, with a new TREE check. TREE is off when new and after loading a preset. With TREE on, the reverb's mono sum is unchanged (largest difference 1.5e-08 of 0.41), and its sides change by +1.5 dB at 250 Hz, 0.0 dB at 1 kHz, +1.8 dB at 4.5 kHz and −10.9 dB at 16 kHz.
- **pluginval** at strictness 10 on the Linux VST3s of VITALS, TRANSPLANT and AZIMOTH, three random seeds each: SUCCESS.
- **tools/stress (ASan) on AZIMOTH:** 27 of 28 ok. The one finding is at the default settings, where TREE is off: a delay of 71 samples (1.5 ms) against a reported latency of 0, which fits the default placement's travel time in the room, not TREE. It was not compared with the released 1.0.1.

Not checked: the new line, the new switches and the TREE knob on screen (none of the three has a screenshot tool in the repository; AZIMOTH's pictures do not show the TREE knob yet), any of this in a DAW, or run on Windows or a Mac. Everything was measured, not listened to.

## Push order
Main was pushed first. Make the tag v2.45.0 on main from github.com (Releases, Draft a new release), which starts the release build.

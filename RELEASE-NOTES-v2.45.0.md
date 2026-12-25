# Noise Division v2.45.0

## VITALS 1.5.0
- **The TREE shape in STEREO WIDTH.** A dashed line beside yours (and the reference's): the width each 1/3 octave would have with TARE's TREE applied to your track. Your own width in the mids (500 Hz to 2 kHz, where TREE leaves it as it is) is the measure, so it shows the shape at your width, not someone else's. For a track that is 20 % in the sides through the mids, the line runs about 6 % at 40 Hz, 27 % at 250 Hz, 20 % at 1 kHz, 29 % at 4 kHz and 2 % at 16 kHz. It can be hidden in the module's menu.

## TRANSPLANT 1.10.0
- **TREE for the side.** With EDM BALANCE and MID/SIDE, the side never had anything to match: without a reference it got no curve. A new **TREE** switch beside MID and SIDE steers each band's side towards the same TREE shape, at your own width in the mids: open low mids, the mids as they are, open upper mids, a closed top. Under 120 Hz the side is left alone, as always. Off by default, so existing sessions sound the same.

## Website
- VITALS and TRANSPLANT: the TREE shape on their pages and in their manuals.

## How it was checked
- **TRANSPLANT's side curve**, with its own curve functions: on a side 10 dB under the mid everywhere, the correction is +1.57 dB at 212 Hz, 0.00 dB at 1 kHz, +1.92 dB at 4.5 kHz, −8.45 dB at 12 kHz and −12.05 dB at 16 kHz, where TREE asks for +1.58, 0.00, +1.94, −8.45 and −12.04 dB. The default RANGE (12 dB) holds the whole shape.
- **VITALS' TREE line**, worked out the same way as the module draws it (the numbers above).
- **pluginval** at strictness 10 on the Linux VST3s of VITALS and TRANSPLANT, three random seeds each: SUCCESS.

Not checked: the new line and the new switch on screen (neither plugin has a screenshot tool in the repository), any of this in a DAW, or run on Windows or a Mac. Everything was measured, not listened to.

## Push order
Main was pushed first. Make the tag v2.45.0 on main from github.com (Releases, Draft a new release), which starts the release build.

# Noise Division v2.45.1

## AZIMOTH 1.1.1
- **The TREE switch no longer covers DELAY.** In the PLACE layout, 1.1.0 put the TREE pill over its knob, on top of the DELAY pill. It now sits under the TREE knob's value; in CLASSIC it stays over the knob, where there is room. The sound is unchanged.

## Website
- Pictures brought up to date:
  - **AZIMOTH:** the main picture, PLACE, 3D, MICS, TRACKS, Room shapes, CLASSIC, Strip views, Presets and the numbered manual overview show the TREE switch and knob.
  - **VITALS:** MIXING, SPECTRAL, LOW END, STEREO CHECK, STREAMING and MIX DOCTOR show v1.5.0; REFERENCE shows the TREE line in STEREO WIDTH.
  - **SAUCE:** the main picture and the manual overview show PEAK ADDED.
  - **BASSYNCER:** the two FOCUS pictures show PEAK ADDED.
  - **TRANSPLANT:** the main picture shows PEAK ADDED in METERS.
- The manuals of AZIMOTH, SAUCE, BASSYNCER, TRANSPLANT and VITALS were rebuilt with them.
- Screenshot tools for the website's pictures are now in the repository: AZIMOTH (AzShot), SAUCE (SauceShot), BASSYNCER (BassyncerShot), TRANSPLANT (TpShot) and VITALS (VtShot).

## How it was checked
- **AZIMOTH's host test** (tests/HostTest): 123 of 123 pass.
- **pluginval** at strictness 10 on AZIMOTH's Linux VST3, three random seeds: SUCCESS.
- **The pictures:** each changed part was rendered from the current code with that picture's settings, put into the picture, and looked at. Where a new element needed room, the rows under it were moved down (TRANSPLANT's METERS) or the box was extended (SAUCE's legend). VITALS' REFERENCE line was worked out the way the module does it, from the white curve in that picture, and drawn in the module's style.

Not checked: any of this in a DAW, or run on Windows or a Mac.

## Push order
Main was pushed first. Make the tag v2.45.1 on main from github.com (Releases, Draft a new release), which starts the release build.

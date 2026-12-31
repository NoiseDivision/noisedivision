# Noise Division v2.53.0

## New: BACKDRAFT 1.0.0, risers from your own samples
- **Drop in a short sample**, a vocal cut, a stab or a cymbal, and get a **riser, a downlifter or a drone** made from it: 1/2 to 16 bars at the song's tempo, ending on the drop to the sample.
- **ANOTHER**: a new variation with every click, with its own settings for downlifters. BACK returns to the ones before.
- **Lines** for volume, filter, pitch, width and grit, before and after the drop. Double-click adds a dot, double-click a dot deletes it.
- **ECHO** on the grid, faster towards the drop; **PHASER, CHORUS and FLANGER** that always meet the drop at the same point; white or pink noise under it.
- **AT THE DROP**: the sample, an impact or both, with delay and reverb. The sample's **KEY** is read from its file name or heard in it, and the impact lands on it.
- Play it from MIDI, drag it into the DAW, or save a WAV. The sample is saved inside the project.

## Website
- BACKDRAFT's page and manual, with samples to play: a vocal and a cymbal, and what BACKDRAFT made from each. It is in the **Movement** group on the home page.

## Checks (BACKDRAFT)
- Engine and plugin tests: all OK. pluginval, strictness 10, seeds 0x1a2b, 0x66406dd and 0x7f00: SUCCESS.
- The stress tests and the plugin test under AddressSanitizer: no memory findings. (The bypass test compares with a dry input, which an instrument doesn't have.)
- Linux only: not run in a DAW or built on Windows or macOS here. Measured, not listened to.

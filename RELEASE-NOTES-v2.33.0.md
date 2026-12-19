# Noise Division v2.33.0

A fix release for 14 plugins, from a review of the whole suite and a new stress test (tools/stress). No new features and no changed controls. Apart from FLASHOVER's low end, the sound is the same sample for sample.

## Fixed across the suite
ALLOY 1.0.1, AZIMOTH 1.0.1, BASSYNCER 1.0.1, CHAINR 1.3.1, FLASHOVER 1.1.1, HAZMAT 1.1.1, MASTERFUSE 1.0.1, PEAKSLAYER 1.2.2, SHEAR 1.1.1, SNAPLINE 1.3.2, SOLID 1.0.1, SPECTRAKILL 1.0.1, TRANSPLANT 1.8.1, and SAUCE 1.1.1 (the second point only: its bypass was fixed in 1.1.0).
- **Bypass from the DAW**: a bypassed plugin let the sound through early, by the latency it reports (up to 8448 samples in TRANSPLANT, 2054 in FLASHOVER, 2048 in SPECTRAKILL, 1082 in SNAPLINE). It now passes the dry sound at the right time, at any setting.
- **A bad sample from another plugin**: one NaN or infinite sample from a plugin earlier in the chain left FLASHOVER, MASTERFUSE, SOLID, HAZMAT, BASSYNCER, CHAINR, SHEAR, AZIMOTH and SAUCE silent or broken until they were reloaded. Such samples are now treated as silence in all 14.

## FLASHOVER 1.1.1
- The harmonic search read outside its buffer for the lowest peaks (70 to 280 Hz at 48 kHz), so which low harmonics were found depended on chance. Fixed. On the test signal the 100 to 300 Hz range is 0.2 to 0.7 dB lower than before; everything else is within 0.1 dB.
- It no longer takes memory on the audio thread.

## PEAKSLAYER 1.2.2
- A block larger than the DAW announced wrote past the oversamplers' buffers, which could crash the DAW. Such blocks are now processed in pieces.

## TRANSPLANT 1.8.1
- The same with HEAR ON active. Fixed the same way.

## AZIMOTH 1.0.1
- A block larger than the DAW announced passed the dry sound, so the room dropped out for that block. It is now processed in pieces.

## BASSYNCER 1.0.1
- In a bounce that runs slower than real time, linked copies could count as gone and the layers lost their link, so the bounce could differ from playback.

## Smaller
- ALLOY, CHAINR, HAZMAT, PEAKSLAYER, SHEAR, SOLID and SPECTRAKILL tell the DAW about a latency change from the right thread (in a bounce, at once).
- SOLID and SNAPLINE (GLUE): changing the oversampling takes no memory on the audio thread. CHAINR and BASSYNCER: nor does a block larger than announced.

## Known, not changed
- AZIMOTH applies room settings (DECAY, SIZE and the like) from its window timer. Automating them in a fast bounce comes out in steps and can differ from playback.
- VITALS analyses on the window's thread. With its window open during a fast bounce, the DAW's interface can get sluggish.
- MERGE and VITALS are unchanged in this release.

## How it was checked
tools/stress builds every plugin with a memory checker and runs it through: random settings (all lowest, all highest, 60 rounds), blocks of 1, 333 and larger than announced, 22 to 192 kHz, a mono track, bad samples, the DAW's bypass at 40 random settings, the reported latency against the measured delay, saved and damaged state data, odd transport, and audio on its own thread while the window opens and closes and states load. All 14 pass with no memory errors. Before and after the fixes, 10 plugins give the same output sample for sample; PEAKSLAYER and TRANSPLANT differ by no more than two runs of the old build differ from each other.

Not checked: in a DAW, on Windows or macOS, or by ear.

## Website
- New version numbers on the 14 plugin pages and in their PDF manuals.

## Push order
Unzip after v2.32.0 (SAUCE 1.1.0, which this release takes to 1.1.1). Plugins changed: push the tag v2.33.0 first, wait for the release build, then push main.

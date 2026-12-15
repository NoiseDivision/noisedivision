# Noise Division v2.27.2

## SNAPLINE 1.3.1 and PEAKSLAYER 1.2.1: PARTS fixes
- A part that leaves a setting empty ("knob") now takes that knob back to your own setting. Before, the knob stayed where the previous part had put it (set the intro's CLIP to 4, leave the drop empty: the drop now plays your own 5 again).
- Your own setting is kept with the project. To change it, turn the knob while a part plays that leaves it empty (or before the first part).
- The switch to your own setting is sample-exact, like the parts' own values.

## SNAPLINE 1.3.1: GAIN follows the parts
- A part's GAIN is now the GAIN knob's value while the part plays (0 to 20 dB), and the GAIN tank moves there. Empty: your own GAIN. Turning GAIN while a part with its own GAIN plays changes that part.
- Under GAIN, SECTIONS now shows only which part plays (the dB readout is gone: the tank shows it).
- Projects saved with the earlier PARTS keep their sound: each part's GAIN (an amount added to GAIN) becomes the GAIN it added up to.

Manuals and website texts updated. Goes on top of v2.27.0 and v2.27.1.

## After unzipping into the repo
Nothing to delete.

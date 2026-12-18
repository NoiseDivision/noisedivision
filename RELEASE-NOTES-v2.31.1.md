# Noise Division v2.31.1 (website only)

## "Every mode, every view" on five more pages
New screen galleries, made by running each plugin on real audio:
- **SOLID**: NEEDLE, the SONG MAP (a whole song's gain reduction with its sections and the TARGET line), and M / S with ANALOG and the helpers.
- **SAUCE**: BODY, HERO and BASE with their linked INGREDIENTS, STEREO FIELD M+S, and OFF with a sidechain.
- **TRANSPLANT**: the match, MATCH, SECTIONS, KEY, REFERENCES, METERS and MID/SIDE, with a reference loaded and both tracks cut into sections.
- **SPECTRAKILL**: STEREO, M / S, SIDECHAIN and UP.
- **MASTERFUSE**: the knob, and the ADVANCED drawer.

MERGE and FLASHOVER have one screen each, so they have no gallery.

## AZIMOTH page
- The moth demo comes first and is named **Azimuth**. It was re-rendered with the moth 2 m away.
- The vocal demo uses the new dry vocal and runs in the CLASSIC view (PLATE · VOCAL GOLD, MIX 0–100 %).

## Tools
tools/render/video/vshot has new options, and SAUCE and TRANSPLANT now have renderers:
- `--click TEXT` presses a button in the plugin's window.
- `--extra "file;id=value;prop:key=value"` adds more copies of the plugin in the same process (SAUCE's linked tracks).
- `--wait MS` waits for background analysis.
- `--prop ref=... / mine=...` loads TRANSPLANT's reference and track.

No plugin changes: push to main only. Unzip after v2.31.0.

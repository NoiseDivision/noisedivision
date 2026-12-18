# Noise Division v2.30.1 (website only)

- HAZMAT page: a KIT MAP screen in the gallery (after BUS). It's a real scan of the demo drum loop, with the kick's BODY, BOX and CLICK, the rim's KNOCK and RING, and the hats' AIR. Also added to the HAZMAT manual.
- Fix: a video demo's AFTER badge and play button no longer show through the Plugins menu or over the sticky header. The player now keeps its layers to itself.
- Every page links the updated stylesheet (new cache tag), so browsers pick up the fix straight away.
- tools/render/video: vshot takes `--prop key=value` (HAZMAT: `view=map` opens the KIT MAP), `--scan` (starts SCAN with the audio) and `--still S` (saves the window at S seconds). The KIT MAP shot was made with:
  `hazmat_vshot Before_Drumloop.wav out --preset "BUS · SMASH ROOM" --prop view=map --scan --scale 2 --still 12.5`

No plugin changes: push to main only. Unzip after v2.30.0.

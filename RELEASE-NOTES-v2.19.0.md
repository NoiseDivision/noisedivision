# Noise Division v2.19.0

## CHAINR 1.3.0 (formerly RECOIL)
RECOIL has a new name and a new look. The sound is the same.
- New name: CHAINR. New logo, new cyan colours on every panel, the meters and the display, and new icons.
- Sessions saved with RECOIL open in CHAINR with every setting: it keeps RECOIL's plugin ID. Some DAWs keep showing the old name until they rescan their plugins.
- Your RECOIL presets and shapes are copied to CHAINR the first time it opens. The SHAPES bank is now called CHAINR.
- Remove RECOIL before installing CHAINR (RECOIL.vst3, RECOIL.component and the RECOIL app). With both installed, the DAW sees two copies of one plugin.
- VST3, AU and a standalone app, Windows and macOS. New user manual (PDF) with new pictures.

## VITALS 1.3.0
- PEAKMAP: what is using up your headroom. A new layout and four new modules:
  - PEAK TERRAIN: the spectrogram as a landscape, with the peak events lit (amber to red as they near 0 dBTP) and what the mix itself hides.
  - PEAK EVENTS: the peaks grouped into events (a kick, a snare, a drop), each with its true and sample peak, length, the band that holds its energy, its character (transient, sustained, tonal, noise-like), crest and side. Sort them, set how many it finds, or look at the last 60 seconds only.
  - ENERGY SHARE: one event by band, with its mid and side.
  - HEADROOM: what the 20 loudest events have in common, why it matters, and what to look at.
- Fixed: a crash when RESET was pressed while CLASH or the SESSION modules were on screen.

## Website
- CHAINR page, manual and download buttons. The old RECOIL address takes you to the CHAINR page.
- VITALS page and manual: PEAKMAP, with a new picture.

## After unzipping into the repo
A zip can't delete files, so delete these by hand (they are replaced by the CHAINR ones):
- `plugins/RECOIL/`
- `docs/img/recoil.webp`, `docs/img/og/recoil.jpg`, `docs/img/manual/recoil-*.jpg`
- `docs/manuals/RECOIL-User-Manual.pdf`
- `docs/audio/recoil/` (copied to `docs/audio/chainr/`)

Keep `docs/plugins/recoil/index.html`: it is now the redirect to the CHAINR page.

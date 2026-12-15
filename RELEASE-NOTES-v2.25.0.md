# Noise Division v2.25.0

## FLASHOVER 1.1.0 (formerly PYRE)
PYRE has a new name: FLASHOVER. Other plugins already use the name PYRE. The sound is the same.
- New name and logo. The logo, the legend and the empty display now say FLASHOVER, and HARMONIC LOUDNESS moves along to make room.
- Sessions saved with PYRE open in FLASHOVER with every setting: it keeps PYRE's plugin ID. Some DAWs keep showing the old name until they rescan their plugins.
- The HELP setting carries over from PYRE the first time FLASHOVER opens.
- Remove PYRE before installing FLASHOVER (PYRE.vst3, PYRE.component and the PYRE app). With both installed, the DAW sees two copies of one plugin.
- VST3, AU and a standalone app, Windows and macOS. New user manual (PDF) with new pictures.

## Website
- FLASHOVER page, manual, picture and download buttons. The old PYRE address takes you to the FLASHOVER page.

## After unzipping into the repo
A zip can't delete files, so delete these by hand (they are replaced by the FLASHOVER ones):
- `plugins/PYRE/`
- `docs/img/pyre.webp`, `docs/img/og/pyre.jpg`, `docs/img/manual/pyre-overview.jpg`
- `docs/manuals/PYRE-User-Manual.pdf`
- `docs/audio/pyre/` (copied to `docs/audio/flashover/`)

Keep `docs/plugins/pyre/index.html`: it is now the redirect to the FLASHOVER page.

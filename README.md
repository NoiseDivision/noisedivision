# Noise Division

29 free, open-source audio plugins for producers. VST3 and standalone apps on Windows; AU, VST3 and standalone apps on macOS.
(TRANSPLANT has no standalone app: it needs a DAW.)

**[Download and manuals: noisedivision.net](https://noisedivision.net)** · [Contributing](CONTRIBUTING.md) · [Security](SECURITY.md) · [Code signing policy](https://noisedivision.net/code-signing-policy/)

**Loudness**

- [**PEAKSLAYER**](https://noisedivision.net/plugins/peakslayer/): Shave the peaks so drums and masters sit louder without pumping.
- [**SNAPLINE**](https://noisedivision.net/plugins/snapline/): Glue, focus, clip and limit on the master.
- [**STITCH**](https://noisedivision.net/plugins/stitch/): The very last plugin: repairs only the peaks between the samples, and leaves every other sample untouched.

**One knob**

- [**SPOTLIGHT**](https://noisedivision.net/plugins/spotlight/): A whole vocal chain: gate, tune, compression, tone, de-essing and space, with 44 presets by genre.
- [**TARNISH**](https://noisedivision.net/plugins/tarnish/): The sound of a cassette, a reel, a record, a video tape, a sampler or a phone line.
- [**MASTERFUSE**](https://noisedivision.net/plugins/masterfuse/): A full mastering chain: compression, saturation, width, air and a limiter.

**Drums**

- [**MERGE**](https://noisedivision.net/plugins/merge/): Layer up to 8 drum samples into one hit that doesn't fight itself.
- [**HAZMAT**](https://noisedivision.net/plugins/hazmat/): A fatter low end, a crisp top and air for a drum bus, with zero latency.
- [**BRUNT**](https://noisedivision.net/plugins/brunt/): A transient shaper you draw: see the hit, then pull its front, body and tail where you want them.

**Low end**

- [**CHAINR**](https://noisedivision.net/plugins/chainr/): Shape-based sidechain ducking: sync, MIDI, audio or a map of your drums.
- [**BASSYNCER**](https://noisedivision.net/plugins/bassyncer/): Stacked basses that move as one, lined up where they meet.

**Rhythm**

- [**ALLIGATER**](https://noisedivision.net/plugins/alligater/): Six lanes of drawn curves, gate, duck, filter, time, width and crush, over the music itself.

**Movement**

- [**WAVER**](https://noisedivision.net/plugins/waver/): Chorus, flanger, phaser and more, with guards that keep the bass solid and the mono sum full.
- [**T-MINUS**](https://noisedivision.net/plugins/tminus/): One fader for the whole build-up: everything climbs with THRUST and lands on the drop.
- [**BACKDRAFT**](https://noisedivision.net/plugins/backdraft/): Risers, downlifters and drones made from a sample of your own song.

**Heat**

- [**SHEAR**](https://noisedivision.net/plugins/shear/): Cuts the sound into slices, by frequency, texture, polarity, time or mid/side, and distorts each one its own way.
- [**FLASHOVER**](https://noisedivision.net/plugins/flashover/): Makes leads dense as a saw, then drives them into a soft ceiling.

**Balance**

- [**TARE**](https://noisedivision.net/plugins/tare/): Gain staging in one click, with balance, width, bass mono and monitor switches.
- [**SAUCE**](https://noisedivision.net/plugins/sauce/): The tracks that must be heard get room, only where they clash.
- [**DECANT**](https://noisedivision.net/plugins/decant/): Splits a finished song into stems on your computer and rebalances it: the vocal up, the bass down, no project needed.
- [**QUENCH**](https://noisedivision.net/plugins/quench/): A track compressor that sets itself: pick the job, turn one knob.
- [**SOLID**](https://noisedivision.net/plugins/solid/): Console bus glue, level-matched, with a punch meter.

**Tone**

- [**ALLOY**](https://noisedivision.net/plugins/alloy/): Classic tube, British and American EQ curves, plus digital tricks.
- [**SPECTRAKILL**](https://noisedivision.net/plugins/spectrakill/): Harsh peaks and resonances pushed down only where they poke out.
- [**VERDICT**](https://noisedivision.net/plugins/verdict/): Hears the whole song, then cuts only the rings it is sure of, and says why.
- [**TRANSPLANT**](https://noisedivision.net/plugins/transplant/): Match EQ that matches your drop to the reference's drop.

**Space**

- [**AZIMOTH**](https://noisedivision.net/plugins/azimoth/): A spatial reverb: link the tracks to one room and place each one in it, on headphones, speakers or mics.
- [**RECALL**](https://noisedivision.net/plugins/recall/): A delay with eight machines inside: every repeat goes through the machine again.

**Metering**

- [**VITALS**](https://noisedivision.net/plugins/vitals/): Every meter a mix needs on one screen, plus a strip on your monitor's edge.

## What is where

```
plugins/            the JUCE projects (each builds on its own with CMake)
docs/               the website (GitHub Pages serves this folder)
scripts/            packaging: Windows .zip and macOS .pkg installers
.github/workflows/  builds everything on GitHub's Windows and Mac machines
```

## Publish a new version

1. Bump `project(... VERSION x.y.z)` in each `plugins/*/CMakeLists.txt` you changed.
2. Create a tag named `v` + the version, e.g. `v1.0.1`, and push it
   (GitHub Desktop: Repository > Create tag... then Push origin;
   or on github.com: Releases > Draft a new release > choose a new tag > Publish).
   Pushing just the tag is best: the release is then created at the end of the build, with all its files,
   so the website's download links never point at an empty release. If you publish the release on
   github.com first, the workflow points "latest" back at the previous release until the files are in.
3. The **Build plugins** workflow builds Windows and macOS, then attaches these files to that release:

   | Plugin     | Windows                  | macOS                  |
   |------------|--------------------------|------------------------|
   | PEAKSLAYER | `PEAKSLAYER-Windows.zip` | `PEAKSLAYER-macOS.pkg` |
   | SHEAR      | `SHEAR-Windows.zip`      | `SHEAR-macOS.pkg`      |
   | MASTERFUSE | `MASTERFUSE-Windows.zip` | `MASTERFUSE-macOS.pkg` |
   | SPECTRAKILL | `SPECTRAKILL-Windows.zip` | `SPECTRAKILL-macOS.pkg` |
   | CHAINR     | `CHAINR-Windows.zip`     | `CHAINR-macOS.pkg`     |
   | FLASHOVER  | `FLASHOVER-Windows.zip`  | `FLASHOVER-macOS.pkg`  |
   | SNAPLINE   | `SNAPLINE-Windows.zip`   | `SNAPLINE-macOS.pkg`   |
   | TRANSPLANT | `TRANSPLANT-Windows.zip` | `TRANSPLANT-macOS.pkg` |
   | VITALS     | `VITALS-Windows.zip`     | `VITALS-macOS.pkg`     |
   | MERGE      | `MERGE-Windows.zip`      | `MERGE-macOS.pkg`      |
   | ALLOY      | `ALLOY-Windows.zip`      | `ALLOY-macOS.pkg`      |
   | SOLID      | `SOLID-Windows.zip`      | `SOLID-macOS.pkg`      |
   | SAUCE      | `SAUCE-Windows.zip`      | `SAUCE-macOS.pkg`      |
   | HAZMAT     | `HAZMAT-Windows.zip`     | `HAZMAT-macOS.pkg`     |
   | BASSYNCER  | `BASSYNCER-Windows.zip`  | `BASSYNCER-macOS.pkg`  |
   | Full suite | `NoiseDivision-Suite-Windows.zip` | `NoiseDivision-Suite-macOS.pkg` |

   The suite holds every plugin: on Windows one folder per plugin, on macOS one installer where
   Customize lets people untick any plugin. To add a plugin, add it to `scripts/plugins.sh` and the
   workflow's build list; both suites pick it up automatically. A plugin without a standalone app
   (TRANSPLANT) is also listed in `NO_STANDALONE` in `scripts/plugins.sh`.

   Only the plugins that changed are compiled, on Windows and macOS alike. Each plugin's finished
   build is kept on a hidden pre-release called **build-cache**, named after the fingerprint of its
   `plugins/<NAME>/` folder, and reused until a file in that folder changes. Editing the workflow or
   another plugin doesn't trigger a rebuild, and the saved builds don't expire. Every release still
   has every plugin and both suites. Leave build-cache in place (it's never the "latest" release the
   site links to); if it's deleted, everything compiles once more. To force a full rebuild:
   Actions > Build plugins > Run workflow, tick **Rebuild every plugin**.

The website's buttons link to `releases/latest/download/<file>`, so they always point at the
newest release. `GITHUB_REPO`, the donation links and the download file names are at the top of `docs/assets/site.js`.

To try a build without publishing: Actions tab > Build plugins > Run workflow. The files appear
under **Artifacts** on the run's page.

## macOS signing

The Mac installers are not signed with an Apple Developer ID, so the first time, macOS asks the user
to allow the installer (System Settings > Privacy & Security > Open Anyway). The website explains this.
With an Apple Developer account ($99/year) the installers can be signed and notarized so that
step disappears. Signing would be added to `scripts/package-mac.sh` (codesign with the Developer ID, then notarytool).

## Build on your own computer

```
cmake -S plugins/SHEAR -B build/SHEAR
cmake --build build/SHEAR --config Release
```

## The website

`docs/` is generated, apart from `docs/assets/site.css` (the look), `docs/assets/site.js` (settings and
the menu), `docs/img/` and `CNAME`. To change the text, edit `scripts/site/content.py`, then run:

```
pip install playwright pypdf pillow
python -m playwright install chromium

python scripts/site/build.py      # all pages and sitemap.xml
python scripts/site/manuals.py    # the PDF manuals in docs/manuals/
python scripts/site/og.py         # the share images in docs/img/og/ (only when a screenshot changes)
```

```
docs/index.html                  home: all plugins as cards
docs/plugins/<name>/index.html   one page per plugin
docs/contact/  docs/donate/      contact and donate pages
docs/404.html                    shown for any address that doesn't exist
docs/manuals/<NAME>-User-Manual.pdf
```

**Adding a plugin:** add a screenshot to `docs/img/`, an entry to `PLUGINS` in `content.py`, its file names to
`FILES` in `site.js`, and run the three scripts. The menu, home page, footer, sitemap and "more plugins"
strips pick it up automatically. (The signal-chain graphic on the home page lists every plugin; add a node to
`trace()` in `build.py` for a new one.)

To preview locally: `cd docs` then `python -m http.server`, and open http://localhost:8000.

## Before/after audio on the plugin pages

`tools/render/` builds a small command-line renderer for each plugin from its own source code, and
`demos.py` runs the four sample clips through them:

```
cmake -S tools/render -B tools/render/build -DCMAKE_BUILD_TYPE=Release
cmake --build tools/render/build
python tools/render/demos.py <folder with Before_Drumloop.wav, Before_Bassloop.wav, Before_Vocal.wav, Before_Mix.wav> tools/render/build/bin
python scripts/site/build.py
```

The settings used for each plugin and clip are at the top of `demos.py`. CHAINR's and FLASHOVER's players are bounced from a real session instead (a sidechain, a song map or a whole mix):
`python tools/render/bounces.py chainr|flashover <folder with the bounces>` encodes them (the expected file names are at the top of that script), and `demos.py` keeps them. It writes the MP3s to
`docs/audio/` and the player data to `scripts/site/demos.json`. (Needs `pip install numpy soundfile pyloudnorm`
and ffmpeg.) Render again whenever a plugin's sound changes.

## License

The plugins are open source under the **GNU AGPL v3** (`LICENSE`). `NOTICE.md` says what that covers: the names, the logos
and the website's contents are not part of it. Code signing policy: https://noisedivision.net/code-signing-policy/

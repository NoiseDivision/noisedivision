# Noise Division v2.44.0

## TARE 1.2.0
- **BANDS: width by band.** Turn BANDS on and the scales give way to a tree of five bars, the lows at the bottom. Drag a bar sideways for that band's width (0 to 200 %), and drag the frequencies on the left to move the splits. It works with gentle EQ on the stereo part only (a low shelf, two wide bells, a high shelf, their gains worked out so each band sits at its width), so the middle and any mono sound pass untouched, nothing rings before a hit and there is no latency. WIDTH scales every band.
- **PHASE FLOOR.** The least that left and right of a band may agree. At 0, the default, no band ever goes out of phase however wide it is set; material that is already below the floor is brought up to it. What it holds back shows hatched on the bar.
- **TREE.** One click for the classic mastering shape: 50 % under 90 Hz, 120 % to 500 Hz, 100 % to 2 kHz, 125 % to 10 kHz, 25 % above it, with PHASE FLOOR at 0. Also as two presets: TREE: NARROW LOWS, CLOSED TOP, and TREE: MONO LOWS, CLOSED TOP, which adds BASS MONO SUM at 90 Hz for fully mono lows.
- **PEAK readout.** By the IN and OUT meters: how much TARE adds to the peaks (details under PEAK readouts below).
- **MATCH PAIR shows peaks too.** AFTER now also says how much higher the plugins between the pair left the peaks at the same loudness. Move the pair along a chain to find the stage that adds them.

## PEAK readouts
A filter that turns the phase can raise the peaks of a bass, a pad or a voice a little off centre, and every dB it adds is a dB the limiter has to take back. The plugins where that can happen now show it:
- **TARE 1.2.0:** PEAK, by the IN and OUT meters.
- **SPOTLIGHT 1.3.0:** PEAK, above the IN and OUT meters, measured before the safety limiter.
- **TRANSPLANT 1.9.0:** PEAK ADDED, in METERS.
- **SAUCE 1.2.0:** PEAK ADDED, on the screen.
- **BASSYNCER 1.1.0:** PEAK ADDED, in FOCUS's HEADROOM GAINED tile.
- **ALLOY 1.2.0:** PEAK, under the output VU.

How they read: the true peak against the loudness, every 100 ms, of what comes out against what went in, averaged over the last 10 seconds. What went in is given the same gain the output has at that moment, so level controls, EQ boosts, the loudness that width adds and ducking all read 0. What shows is what a plugin does to the shape of the wave: peaks raised by a phase turn, a resonance or saturation read above 0 and turn red over 0.5 dB, while clipping, limiting and compression read below 0. If it rises, fix it at that stage first (less of whatever does it, a gentler shape); use a linear-phase mode where there is one and pre-ringing is no problem, never on drums. Each plugin's help names its own fix.

## Website
- TARE's page and manual: BANDS, TREE, PHASE FLOOR, PEAK and MATCH PAIR's peaks, new pictures, a new numbered overview, and a picture of the tree.
- SPOTLIGHT, TRANSPLANT, SAUCE, BASSYNCER and ALLOY: the PEAK readouts on their pages and in their manuals. SPOTLIGHT's pictures show v1.3.0 and the PEAK row.
- Mastering workflows: two new sections, *Watch the peaks at every stage* (the readouts, a pair of TAREs around any chain, fixing at the source) and *Latency and sidechains* (how the DAW makes up for latency, keys taken before high-latency plugins, plugins that link without routing, tracking, modes that change the latency).

## How it was checked
- **TARE's own tests** (tests/EngineTest, EngineFuzz, PluginTest): all pass, with new checks.
  - Mono sound through TREE at WIDTH 160 % comes out identical to the bit.
  - BANDS at unity with the floor off passes bit for bit.
  - TREE's side measures −6.0 dB at 45 Hz, +1.6 dB at 212 Hz, 0.0 dB at 1 kHz, +1.9 dB at 4.5 kHz and −12.0 dB at 16 kHz.
  - PHASE FLOOR 0 holds an opposed sound at 200 % at exactly 0 agreement.
  - PEAK reads 0.00 dB with nothing on and on mono sound with TRIM and GAIN moved.
  - MATCH PAIR's peaks read 0.00 dB for a chain that only changes the level, and −4.2 dB for one that clips.
  - CPU: 0.7 % of one core with everything on.
- **The PEAK meter itself:** harmonics lined up in phase read +6.4 dB; a level change reads 0.00 dB; a tone ducked 12 dB for 0.2 s of every 0.5 s reads +0.06 dB.
- **SAUCE:** a 70 Hz tone ducked 12 dB by a kick (QUICK and SLOW-COOKED, linked and sidechained) reads −0.06 to +0.05 dB. ALIGN's tests pass.
- **SPOTLIGHT:** its tests pass. PEAK reads 0.00 dB with the knob at 0. On the first preset it reads +0.46 dB, and +1.09 dB in LIVE, where the high-pass is minimum phase.
- **ALLOY:** its plugin tests pass.
- **Mastering tests on TARE** (tools/stress): with TREE, TREE at WIDTH 160 %, every band at 200 % and every band at 0 %:
  - phase cost 0.00 dB on kick, bass, music and voice,
  - no pre-ringing on kick, snare, hat, click or plosive,
  - no distortion, and the DC unchanged.
- **Stereo peaks of TREE** against the same shape with no phase turn: a voice 0.3 ms off centre +0.05 dB, a mix +0.04 dB. A wide detuned pad and a detuned stereo bass +2.0 and +2.3 dB, which is about what BASS MONO already costs on them (+2.5 dB on the pad).
- **pluginval** at strictness 10 on the Linux VST3s of all six plugins, three random seeds each: SUCCESS.
- **tools/stress (ASan):** SAUCE, BASSYNCER and ALLOY 29 of 29 ok; TARE, SPOTLIGHT and TRANSPLANT 28 of 29, each with its known finding:
  - TARE: a negative DELAY is reported as latency, on purpose.
  - SPOTLIGHT: TUNE's latency wanders by a few dozen samples on noise, as in 1.2.0.
  - TRANSPLANT: HEAR ON is set back to off when a project loads, on purpose.

Not checked: any of this in a DAW, or run on Windows or a Mac. Everything was measured, not listened to.

## Push order
Main was pushed first. Make the tag v2.44.0 on main from github.com (Releases, Draft a new release), which starts the release build.

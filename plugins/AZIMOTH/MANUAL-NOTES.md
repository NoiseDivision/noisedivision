# Notes for the AZIMOTH manual

## MICS presets: the rooms behind them

The preset names describe the rooms; the manual can name the studios. AZIMOTH builds each room from its published size
and decay where those exist (its rooms keep fixed proportions per mode, so shapes are close, not exact).

| Preset | Refers to | Basis | Mic setup (type) |
| --- | --- | --- | --- |
| MICS · LONDON SCORING ROOM | Abbey Road Studio 1 | Published: 28.2 x 16.1 x 12.2 m, about 2.2 s (Acoustics Today, 2013) | Decca tree, 2 m, 3 m up (omni sphere) |
| MICS · LONDON CHURCH HALL | AIR Lyndhurst Hall (former Lyndhurst Road Congregational Church, 1884) | Published: 300 m2 hexagonal hall, just under 3 s under its canopy (Sound On Sound) | Decca tree, 2.4 m, 3.5 m up (omni sphere) |
| MICS · NEW YORK WOOD ROOM | Power Station / Avatar Studio A | Published: about 2500 sq ft, 35 ft ceiling, wood-panelled (Sound On Sound, 2012); 1.5 s estimated | ORTF, 2.2 m up (small condenser) |
| MICS · BERLIN BALLROOM | Hansa Studios, the Meistersaal | Published: 266 m2, parquet floor, coffered ceiling (meistersaal-berlin.de); 1.7 s estimated | Blumlein, 2.5 m up (ribbon) |
| MICS · LONDON ROCK ROOM | Abbey Road Studio 2 | Approximate: about 18 x 12 x 7 m, 1.2 s | AB omnis 1 m, 2.5 m up (large smooth) |
| MICS · STONE STAIRWELL DRUMS | Headley Grange stairwell ("When the Levee Breaks") | Approximate: about 3 m square, 12 m high, 2.4 s | AB omnis 0.8 m, 6 m up (ribbon) |
| MICS · ECHO CHAMBER | Underground echo chambers such as Capitol's | Typical values: concrete, 3.2 s | AB omnis 1.2 m, 1.5 m up (large tube) |
| MICS · HOLLYWOOD SCORING STAGE | A large Los Angeles film scoring stage (generic) | Typical values: about 30 x 45 x 17 m, 2 s | Decca tree, 2.6 m, 3.5 m up (omni sphere) |
| MICS · STONE CHAPEL | A small cross-plan stone chapel (generic) | 3.5 s | NOS, 3 m up (small condenser) |
| MICS · SMALL LIVE ROOM | A small wooden live room (generic) | 0.6 s | XY, 1.8 m up (small condenser) |
| MICS · GARAGE DRUMS | A concrete-floored garage (generic) | Typical: about 7 x 8 m, 0.9 s | XY, 1.5 m up (dynamic) |
| MICS · GUITAR ROOM | A small wooden amp room (generic) | 0.5 s | Blumlein, 1.2 m up (ribbon) |
| MICS · BRASS ROOM | A wooden live room for horns (generic) | 0.8 s | NOS, 1.8 m up (dynamic) |
| MICS · VOCAL ROOM | A small treated vocal room (generic) | 0.45 s | XY, 1.7 m up (large tube) |

Before naming studios in the manual: the studio names are trademarks (some are licensed to other plugin makers). Naming
them as the inspiration ("modelled on the published size of ...") is the usual practice; check the wording before release.

## MIC TYPE: estimates, not captures

Say this plainly in the manual: AZIMOTH's mic types are ESTIMATES of classic microphones, made from their published
frequency curves and polar diagrams and from how they're generally described. They were not measured from real
microphones, they don't model any one unit's character, and they are not endorsed by or affiliated with the makers. Each
models four things: the tone on axis (a few filters), how the pickup pattern changes from the lows to the highs (per
band, on the direct sound, every reflection and the tail), proximity effect up close (directional types), and, for the
tube types, gentle even harmonics on the direct sound. IDEAL is the pattern exactly as drawn, with no tone of its own.

| In the plugin | Estimate of | What it models |
| --- | --- | --- |
| IDEAL | (no real mic) | The pattern exactly, flat, no proximity effect |
| LARGE TUBE | Neumann U47 / U48 type | Presence lift about +3 dB at 6 kHz, soft top, slight low lift; wider in the lows and narrower in the highs; proximity; tube colour |
| LARGE SMOOTH | Neumann U67 / AKG C12 type | Gentle lift about +2 dB at 10 kHz, a little low-mid body; pattern changes a little less than LARGE TUBE; proximity; light tube colour |
| SMALL CONDENSER | Neumann KM84 type | Nearly flat, a small lift around 9 kHz, lighter lows; the pattern almost the same at every frequency; proximity |
| OMNI SPHERE | Neumann M50 type (the classic Decca tree mic) | Omni in the lows, beaming forward in the highs; rising top on axis (about +5 dB above 4 kHz); hears less of the room's highs |
| RIBBON | Classic figure-8 ribbons (Coles 4038 / RCA 44 type) | Dark top (about -6 dB above 6 kHz), warm lows, an exact figure-8 at all frequencies; strong proximity |
| DYNAMIC | Shure SM57 / Sennheiser MD 421 type | Presence peak about +4 dB at 5 kHz, thinner lows, early top roll-off; proximity |

The model names are trademarks of their owners and appear here only to describe what each estimate aims at.

## Mic positions

MAIN is the setup (with its type). OUTRIGGERS are two omnis 2 m outside the main pair, in line with it. AMBIENT is two
cardioids 6 m behind the main pair and 2 m above it, 3 m apart, facing the back corners. CLOSE is each track's own spot mic:
the track dry, panned where it sits on the stage, arriving before the room's mics (as real spot mics do; engineers often
delay them to line up with the tree, which AZIMOTH doesn't do). Outriggers and ambient mics use the same MIC TYPE as MAIN.
Positions at OFF cost no CPU. The outriggers and the ambient pair take the 1st- and 2nd-order reflections only (their
3rd-order ones are part of the wash the tail gives them), so each costs about half the main pair; a Decca tree with both
runs at roughly 1.8 times the tree alone.

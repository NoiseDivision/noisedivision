# Noise Division v2.48.1

## SNAPLINE 1.4.1
- **Fixed: the limiter's LONG LOWS did little with SNAP's SMART on.** SMART blends two gains: a slower one and a fast one (1.5 ms) that it leans on for hits. In 1.4.0 LONG LOWS held only the slower one, so on kicks, where SMART leans fast, it was mostly bypassed. Now both hold the part of the limiting the lows need; what the tops add stays as fast as SMART wants.
  - **Drum loop, SNAP with SMART, GAIN +10:** the change in the low end's shape (how much of it is more than a level change) is now −40.7 dB with LONG LOWS against −26.2 dB without (1.4.0: −26.8). At GAIN +6: −41.6 against −30.8. Loudness: 0.1 dB less.
  - With LONG LOWS off, and in the other styles, nothing changes.
- Measured for this release: in SNAP without SMART, LONG LOWS took the drum loop's low end from −29.8 to −42.1 dB (GAIN +10), and with BITE at 100 % from −21.6 to −41.7 dB. On a steady bass SNAP was already clean either way (its gain changes land where the wave crosses zero).

Checked: pluginval at strictness 10 with three seeds, ASan stress tests (Linux build). Measured, not listened to; not run in a DAW, not built on Windows or macOS here.

## Website
- **SNAPLINE:** a Long lows demo: the same mix as the other demos, DENSE, the clipper on CLEAN driven 12 dB, with three buttons: Before, Without LL (both LONG LOWS off), With LL (both on). It's pushed far too hard on purpose, so the difference is easy to hear; With LL comes out 0.8 LU quieter (the player's Match loudness evens that out). On this mix the limiter's LONG LOWS alone changes little (the mix's limiting isn't driven by the lows alone); the difference you hear is mostly the clipper's.
- **SNAPLINE:** the SNAP demo rendered again with 1.4.1 (it uses SMART).
- **SNAPLINE:** a section on reading the meters and LOAD, with a figure of both pages and six steps for using them together.
- **Shorter explainer sections on the site:** SNAPLINE's Long lows and Meters sections and PEAKSLAYER's clip band section now open with three small drawings and one line each, then the figure, three short steps and three facts. The long explanations stay in the user manuals, with a link from each section.
- **Shorter pages, same manuals:** SNAPLINE's SNAP and MASK sections and VITALS' PEAKMAP and THE STRIP sections got the same short form (three drawings with a line each, three steps, three facts). The longest lists and intros elsewhere have a short version on the page too: SNAPLINE's workflow and features, TRANSPLANT's workflow and tips, CHAINR's, SAUCE's and MERGE's tips, MERGE's and ALLOY's intros, MERGE's and TARE's features. Each is now a quarter of its old length or less; the user manuals keep the full text.

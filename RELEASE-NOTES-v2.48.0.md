# Noise Division v2.48.0

## SNAPLINE 1.4.0
Short tops, long lows: the low end is turned down instead of squared off, and a new meter page shows what fills the limiter.

- **LONG LOWS in the limiter** (a button under LINK, on by default). The part of the limiting the lows alone need is held for 20 ms (a bass cycle) and let go over 60 ms, so the gain no longer moves inside a bass wave. What the tops add on top is still caught as fast as the style says.
  - **Drum loop, GAIN +10:** the change in the low end's shape (how much of it is more than a level change) went from −31.7 to −40.3 dB in TRANSPARENT, −24.9 to −39.1 dB in PUNCH and −22.2 to −38.9 dB in DENSE. Loudness: 0 to 0.3 dB less.
  - **The demo mix and a bass track:** no measured change. There the limiter isn't driven by the lows alone.
  - It adds no latency.
- **LONG LOWS before the clipper** (a button in the clipper's drawer, on by default). The lows alone are measured, and the whole sound is turned down, smoothly and just enough, so they stay under the clip line. The clipper takes the tops and leaves the bass round. It never turns the sound down more than the whole sound needs (a squared-off bass's fundamental alone can peak higher than the wave).
  - **A held 50 Hz bass at DRIVE 8:** −49 dB of distortion instead of −18, and a 3 kHz tone riding on it chopped to −32 dB instead of −1 dB (nearly all of it before).
  - **The cost:** less loudness from the clipper where the bass makes the loudness. 1.5 to 2 dB on a bass track alone, which more GAIN doesn't win back (that loudness came from squaring the bass). The demo mix kept its loudness (−8.17 against −8.15 LUFS). On drums, turning DRIVE up got the same loudness back with a cleaner low end (−10.60 against −10.62 LUFS). Turn it off when the bass must be as loud as possible, grit and all.
- **UPWARD looks 5 ms ahead.** It no longer lifts the front of a hit after a quiet part. In a test, a loud burst after a quiet passage came out at its own level (0.50) instead of lifted to 0.98; the quiet passage gets the same lift as before (+6 dB). On the drum loop, UPWARD had added up to 4.6 dB of peak against loudness, mostly from those fronts; the drums now come out 1.6 dB louder at the same ceiling, because the limiter has less to catch.
- **LOAD: what fills the limiter.** METERS · LOAD switches the lower meters to a page of six bands (sub to top). Per band: a red bar for its share of the limiting, a dashed outline for its share of the loudness (BS.1770's weighting). A band that takes more headroom than it gives loudness glows, with how many times more and how much less the limiter would work with it 3 dB lower. Below: held notes against hits in the lows, and the lows' width. Hover a band for the details: its range, the frequency where it pushes the limiter, its level against the ceiling and the mix, its crest (steady or peaky), held notes or hits, its width, and what 3 dB less would save. Measured over the song; click the panel to start again. Metering only: the sound is the same with it or without it, sample for sample.
  - **Checked:** with each band boosted 6 dB in turn, its share of the limiting rose (low mids 7 → 15 %, mids 8 → 24 %, high mids 4 → 11 %, top 4 → 8 %). On a mix with 6 dB more low end, the sub and bass rose from 77 to 90 %.
  - **What it doesn't promise:** more LUFS. On a hard-limited master, turning the bass down at the source let the limiter work 0.6 to 0.9 dB less, but the loudness reading barely moved (the meter loses the bass you took away, and the room it frees gets filled again).
  - At 48 kHz the top band starts at about 5 kHz; the readout shows the real edges.
- **Projects from before 1.4** open with both LONG LOWS switches off, so they sound as they did. UPWARD's look-ahead applies to them too (UPWARD is off by default).
- **Latency:** 10 ms more (UPWARD's and the clipper's look-ahead), about 33 ms at 48 kHz in all. It doesn't change when the switches do.
- With both LONG LOWS switches off, the output is 1.3.3's, sample for sample, 10 ms later.
- **Tried and left out:** a split limiter (the lows on their own slow gain, the tops on a fast one). It cleaned up a hard-pushed mix's low end by 10 dB, but its band split rang before each hit (a pre-echo 10 to 16 dB under the hit, 3.5 ms ahead; with a steeper split 6 dB under, 14 ms ahead) and it cost 0.25 to 0.7 LU. A sub trim with it gained under 0.1 LU.

Checked: pluginval at strictness 10 with three seeds (Linux build). Measured, not listened to; not run in a DAW, not built on Windows or macOS here.

## Website
- **SNAPLINE:** version 1.4.0, the new controls in the features, controls and workflow (a LOAD step), a LOAD picture in the gallery and the manual, the new buttons in the pictures (and numbers 28 and 29 on the overview, 11 on the drawer). All four demos rendered again with 1.4.0, which a new instance starts with. A LONG LOWS section on the page and in the manual (short tops, long lows), with a figure: a kick from a drum loop at DENSE, the limiter's gain without and with LONG LOWS.

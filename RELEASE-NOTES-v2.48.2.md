# Noise Division v2.48.2

## Website
- **STITCH: a demo.** A loud master made from SNAPLINE's demo mix with SNAPLINE (TRANSPARENT, sample peak, GAIN +9 dB, ceiling −1 dB) went through STITCH at CEILING −1 dBTP, with the plugin's window recorded. Three buttons: Before, After and Delta.
  - **Why this master:** a realistic one from a sample-peak limiter, the chain the STITCH page recommends (limiter, then STITCH last). In its 14 seconds, 313 peaks between the samples go over −1 dBTP, the highest by 0.8 dB (true peak −0.2 dBTP).
  - **What STITCH did, measured:** the true peak came down to −1.1 dBTP, 98.8 % of the samples came out untouched, bit for bit, and the loudness changed by 0.004 LU. The deepest dip was 0.86 dB.
  - **Delta** plays at about −61 dB at its real level (inaudible), so the demo turns it up 20 dB and says so. The player's Match loudness leaves that pass alone.
  - The demos play as MP3, which makes peaks of its own between the samples: the demo lets you hear that STITCH changes nothing you can hear, not check the true peak.
- **The demo tool** can now build STITCH's window, turn a pass up by a set amount (kept out of the loudness match), and the player honours that.

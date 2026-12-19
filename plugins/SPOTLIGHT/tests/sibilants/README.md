# Scoring the de-esser

`label.py` marks where the sibilants are in a vocal, slowly and with hindsight (whole frames and their neighbours):
energy in the hiss band, a high spectral centre, a noise-like top and no pitch, at least 18 ms long. It is a
reference, not the truth: it only marks clear S-like sounds, so soft fricatives (f, th, sh) count as "elsewhere".

    SPOT_DUMP=d.bin SpotRender vocal.wav out.wav "preset=MODERN POP AIR" amount=100
    python3 label.py d.bin vocal.wav

`SPOT_DUMP` writes the de-esser's gain reduction (one float per 64 samples); the script reports how many labelled
sibilant frames were reached, the mean cut on them, and how often it worked anywhere else.

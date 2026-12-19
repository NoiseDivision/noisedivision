# How the studio rooms were made

Each `Assets/room-*.flac` is an impulse response rendered from AZIMOTH 1.0.0 (its MICS presets), with the singer placed
where a vocalist would stand in that room and the room's own mic setup listening:

| File | AZIMOTH preset | Mics (the listener) | Singer |
|---|---|---|---|
| room-live | MICS · SMALL LIVE ROOM | XY pair, 44 % across, 35 % from the back | 2.0 m in front, 8 deg right |
| room-rock | MICS · LONDON ROCK ROOM | spaced omnis, 46 % / 30 % | 4.5 m, 6 deg left |
| room-wood | MICS · NEW YORK WOOD ROOM | ORTF, 45 % / 30 % | 4.0 m, 7 deg right |
| room-chamber | MICS · ECHO CHAMBER | spaced omnis, 40 % / 25 % | 3.5 m, 12 deg left (the speaker) |
| room-chapel | MICS · STONE CHAPEL | NOS, 47 % / 35 % | 6.0 m, 5 deg right |
| room-scoring | MICS · LONDON SCORING ROOM | Decca tree, 47 % / 32 % | 5.0 m, 5 deg left |

    AzRender imp.wav out.wav "preset=MICS · ..." mix=100 lisX=.. lisY=.. az=.. dist=.. duck=0

Nobody stands dead centre in a real room, so nothing is on the centre line (that also keeps left and right different).
Then, per file: the direct sound is cut (1.5 ms after its peak: the dry voice is the direct sound), the leading silence
is removed (the convolver's 1024 samples are the pre-delay), the tail is faded out at -55 dB or 3 s, and the energy is
set to the same value for all six. Their levels against each other are in SpotDSP.h (the SPACE stage).

# Noise Division v2.11.0

## TRANSPLANT 1.7.0
- New key detection, built for electronic music.
  - It reads the bass line: the notes it plays, with the kicks left out and the track's tuning taken into account. It also reads the chords and the melody.
  - The bass decides the home note, and the chords decide minor or major.
  - Tested on 150 tracks with known keys: the right Camelot number on 98.7% of them (1.6 managed 69%).
- Camelot codes (9A, 10B...) next to every key: in the KEY drawer, the header and REFERENCES.
- Set a key yourself: click your track's key or the reference's key in KEY and pick one from the list, in Camelot order. A key you set is always used for the shift. "Detect it" goes back to detection.
- KEY says how clear each reading is.
  - "Detected: clear" means the key stands out.
  - "Close call: check it" means another key is nearly as likely. In testing, every wrong reading was marked as a close call.
- Keys of sections are steadier: an intro or break held on a single chord keeps the song's key. A real key change still shows.
- Keys are spelled the way DJ software spells them: Db, Eb, Ab and Bb.
- Projects from earlier versions:
  - References whose files are still in place are read again automatically.
  - For your own track, KEY says "older reading: LEARN again".

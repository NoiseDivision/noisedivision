#!/usr/bin/env python3
"""TARE's before/after players: the mix clip through TARE's own engine (plugins/TARE/tests/DemoRender.cpp).

    python tools/render/tare_demos.py <folder with Before_Mix.wav>

The first tab is a preset; the others are what the MONITOR buttons and BASS MONO's HEAR let you hear. These are
switches for listening, so their level change is real (DIM is 12 dB quieter on purpose). Writes docs/audio/before/<id>.mp3,
docs/audio/tare/<id>.mp3 and TARE's entry in scripts/site/demos.json (the other plugins' entries are kept).
"""
import json
import pathlib
import subprocess
import sys
import tempfile

import numpy as np
import soundfile as sf

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from demos import DOCS, REPO, TARGET_LUFS, PEAK_LIMIT_DB, lufs, peaks, mp3   # noqa: E402

PRESET = ["width=140", "bassOn=1", "bassHz=150", "bassMode=3"]       # WIDER, BASS IN THE MIDDLE
CLIPS = {   # id: (tab, setting shown in the player, engine settings)
    "tawide": ("Wider, bass in the middle", "Preset: WIDER, BASS IN THE MIDDLE · WIDTH 140% · BASS MONO below 150 Hz, ALIGNED", PRESET),
    "taleft": ("LEFT", "MONITOR: LEFT · the left side alone, on both speakers", ["monitor=1"]),
    "taright": ("RIGHT", "MONITOR: RIGHT · the right side alone, on both speakers", ["monitor=2"]),
    "tamono": ("MONO", "MONITOR: MONO · the mix as a mono speaker plays it", ["monitor=3"]),
    "taside": ("SIDE", "MONITOR: SIDE · only what differs between left and right", ["monitor=4"]),
    "tadim": ("DIM", "DIM · 12 dB quieter, for talking over the music", ["dim=1"]),
    "tahear": ("HEAR", "BASS MONO: HEAR · only what is under 150 Hz, as BASS MONO makes it", PRESET + ["hear=1"]),
}


def main(folder):
    x, sr = sf.read(str(pathlib.Path(folder) / "Before_Mix.wav"), always_2d=True)
    x = x * 10 ** ((TARGET_LUFS - lufs(x, sr)) / 20)
    tmp = pathlib.Path(tempfile.mkdtemp())
    exe = tmp / "DemoRender"
    subprocess.run(["g++", "-O2", "-std=c++17", str(REPO / "plugins" / "TARE" / "tests" / "DemoRender.cpp"), "-o", str(exe)], check=True)
    src = tmp / "in.f32"; x.astype(np.float32).tofile(src)
    path = REPO / "scripts" / "site" / "demos.json"
    out = json.loads(path.read_text())
    out["clips"] = [c for c in out["clips"] if c["id"] not in CLIPS]
    entry = {"keepLevel": True, "clips": {}}
    afters = {}
    for cid, (tab, label, args) in CLIPS.items():
        dst = tmp / f"{cid}.f32"
        subprocess.run([str(exe), str(src), str(dst), str(sr)] + args, check=True)
        afters[cid] = np.fromfile(dst, dtype=np.float32).reshape(-1, 2).astype(np.float64)
    pk = 20 * np.log10(max([np.abs(x).max()] + [np.abs(a).max() for a in afters.values()]) + 1e-12)
    g = 10 ** (min(0.0, PEAK_LIMIT_DB - pk) / 20)
    for cid, (tab, label, args) in CLIPS.items():
        b, a = x * g, afters[cid] * g
        mp3(b, sr, DOCS / "audio" / "before" / f"{cid}.mp3")
        mp3(a, sr, DOCS / "audio" / "tare" / f"{cid}.mp3")
        out["clips"].append({"id": cid, "label": tab})
        entry["clips"][cid] = {"setting": label, "louder": round(lufs(a, sr) - lufs(b, sr), 1), "wb": peaks(b), "wa": peaks(a)}
        print(f"tare/{cid}: {label}; {entry['clips'][cid]['louder']:+.1f} LU")
    out["plugins"]["tare"] = entry
    path.write_text(json.dumps(out, separators=(",", ":")))
    print("wrote scripts/site/demos.json")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    main(sys.argv[1])

#!/usr/bin/env python3
"""MASTERFUSE's before/after players: the mix through each preset (MASTERFUSE belongs on the master bus, so only the mix).

    python tools/render/masterfuse_demos.py <folder with Before_Mix.wav> <folder with masterfuse_render>

Every tab is the same mix at AMOUNT 60% through one preset; the real level change is kept (the player has a switch to
match it). Writes docs/audio/before/<id>.mp3, docs/audio/masterfuse/<id>.mp3 and MASTERFUSE's entry in
scripts/site/demos.json (the other plugins' entries are kept).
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

AMOUNT = 60
CLIPS = {   # id: (tab, setting shown in the player, parameters)
    "mfmodern": ("MODERN WIDE", f"Preset: MODERN WIDE · AMOUNT {AMOUNT}% · the original: the crossover bands are what you hear · TRUE PEAK on",
                 ["clean=0", "tree=0", "truepeak=1"]),
    "mfclean": ("CLEAN", f"Preset: CLEAN · AMOUNT {AMOUNT}% · the crossovers only listen, so the phase hardly turns · TRUE PEAK on",
                ["clean=1", "tree=0", "truepeak=1"]),
    "mftree": ("TREE", f"Preset: TREE · AMOUNT {AMOUNT}% · CLEAN with narrower lows and a closed top · TRUE PEAK off",
               ["clean=1", "tree=1", "truepeak=0"]),
}


def main(folder, tools):
    x, sr = sf.read(str(pathlib.Path(folder) / "Before_Mix.wav"), always_2d=True)
    x = x * 10 ** ((TARGET_LUFS - lufs(x, sr)) / 20)
    exe = pathlib.Path(tools) / ("masterfuse_render.exe" if sys.platform == "win32" else "masterfuse_render")
    if not exe.exists() and (pathlib.Path(tools) / "Release" / exe.name).exists():
        exe = pathlib.Path(tools) / "Release" / exe.name
    tmp = pathlib.Path(tempfile.mkdtemp())
    src = tmp / "mix.wav"; sf.write(str(src), x, sr, subtype="FLOAT")
    path = REPO / "scripts" / "site" / "demos.json"
    out = json.loads(path.read_text())
    out["clips"] = [c for c in out["clips"] if c["id"] not in CLIPS]
    entry = {"keepLevel": True, "clips": {}}
    for cid, (tab, label, params) in CLIPS.items():
        raw = tmp / f"{cid}.wav"
        args = [str(exe), str(src), str(raw), "--set", f"amount={AMOUNT}"]
        for p in params:
            args += ["--set", p]
        subprocess.run(args, check=True, capture_output=True)
        y, _ = sf.read(str(raw), always_2d=True)
        pk = 20 * np.log10(np.abs(y).max() + 1e-12)
        heard = y * 10 ** (min(0.0, PEAK_LIMIT_DB - pk) / 20)      # headroom for the MP3 encoding (as demos.py does)
        mp3(x, sr, DOCS / "audio" / "before" / f"{cid}.mp3")
        mp3(heard, sr, DOCS / "audio" / "masterfuse" / f"{cid}.mp3")
        out["clips"].append({"id": cid, "label": tab})
        entry["clips"][cid] = {"setting": label, "louder": round(lufs(heard, sr) - lufs(x, sr), 1), "wb": peaks(x), "wa": peaks(heard)}
        print(f"masterfuse/{cid}: {label}; {lufs(y, sr) - lufs(x, sr):+.1f} LU from MASTERFUSE, sample peak {pk:.2f} dBFS, heard {entry['clips'][cid]['louder']:+.1f} LU")
    out["plugins"]["masterfuse"] = entry
    path.write_text(json.dumps(out, separators=(",", ":")))
    print("wrote scripts/site/demos.json")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])

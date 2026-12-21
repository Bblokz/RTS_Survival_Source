"""Exports the owner's round-4 picks (2026-12-21) as import WAVs: Saved/ShellWhistle/import/S_ShellDescent_<Cal>_<n>.wav.

Every wave in a calibre is front-padded with silence to that calibre's longest pick: a Random cue reports its LONGEST
child as its duration and ScheduleDescentSound starts the cue so that duration ends on impact, so equal lengths keep
every variant's last sample on the impact instead of ending up to 0.17 s early.
"""
import json, os
import numpy as np
import soundfile as sf

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
SRC = os.path.join(ROOT, "Saved", "ShellWhistle", "round4")
OUT = os.path.join(ROOT, "Saved", "ShellWhistle", "import")
PICKS = {"Light": [1, 2, 3, 4, 5, 7, 8], "Medium": [4, 6, 7, 8], "Heavy": [5, 7, 8]}


def main():
    os.makedirs(OUT, exist_ok=True)
    rep = {}
    for cal, picks in PICKS.items():
        waves = [sf.read(os.path.join(SRC, cal.lower(), "SW4_%s_%02d.wav" % (cal, p))) for p in picks]
        sr = waves[0][1]
        n = max(len(w) for w, _ in waves)
        names = []
        for i, ((w, _), p) in enumerate(zip(waves, picks)):
            y = np.concatenate([np.zeros(n - len(w)), w])
            name = "S_ShellDescent_%s_%d" % (cal, i + 1)
            sf.write(os.path.join(OUT, name + ".wav"), y, sr, subtype="PCM_16")
            names.append({"name": name, "from": "SW4_%s_%02d" % (cal, p), "pad_ms": round(1000 * (n - len(w)) / sr, 1)})
        rep[cal] = {"waves": names, "duration": n / sr}
        print(cal, round(n / sr, 3), [x["pad_ms"] for x in names])
    json.dump(rep, open(os.path.join(OUT, "import.json"), "w"), indent=1)


if __name__ == "__main__":
    main()

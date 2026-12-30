"""Reads today's Purple Death sounds straight out of the assets (no editor) into Saved/PurpleFaction/sounds/orig and compares them with the kept waves."""
import glob, io, os, sys
import numpy as np, soundfile as sf
R = "D:/UE5Projects/RTS_Survival/"
T = R + "Source/Tools/PurpleDeathGrowth/sounds/"
src = open(T + "pd_read_waves.py").read(); src = src[: src.rindex("main()")]
g = {"__file__": T + "pd_read_waves.py", "__name__": "reader"}; exec(compile(src, "reader", "exec"), g)
kept = {os.path.basename(p)[:-4]: p for d in ("Saved/Paris/death2/sound/audio", "Saved/Paris/living/pd_sound/audio", "Saved/PurpleFaction/base/*/sounds") for p in glob.glob(R + d + "/*.wav")}
n = bad = 0
for d in ("Environment/PurpleDeathGrowth/Sounds", "Buildings/PurpleDeath/*/Sounds"):
    for p in glob.glob(R + "Content/RTS_Survival/" + d + "/S_*.uasset"):
        name = os.path.basename(p)[:-7]; data = open(p, "rb").read()
        w = g["plain"](data) or g["packed"](data) or g["oodle"](data)
        if not w: print("not readable", name); bad += 1; continue
        x, sr = sf.read(io.BytesIO(w)); sf.write(R + "Saved/PurpleFaction/sounds/orig/" + name + ".wav", x, sr, subtype="PCM_16"); n += 1
        if name not in kept: print("no kept wave", name); continue
        y, _ = sf.read(kept[name])
        if len(y) != len(x) or np.abs(x - y).max() > 2e-3: print("DIFFERS from kept wave:", name, len(x) / sr, len(y) / 48000)
print("in the game:", n, "unreadable:", bad)

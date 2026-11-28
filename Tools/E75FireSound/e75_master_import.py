"""E75 fire sound, step 3: master the 4 picked Donnerschlag variations for import and work out the cue volume.

One shared gain brings the loudest peak to -0.3 dBFS (the four stay equally loud). The cue volume is chosen so the
in-game level sits 1.5 dB above the current KwK 43 cue (its 2-200 m branch, cue volume 0.8 included).
Output: Saved/E75FireSfx/import/S_E75_Donnerschlag_<n>.wav + import.json (cue volume)."""
import json, os
import numpy as np
import e75_fire_lab as L

OUT = r"D:/UE5Projects/RTS_Survival/Saved/E75FireSfx/import"
os.makedirs(OUT, exist_ok=True)
takes = []
for n in range(1, 5):
    data = L.load_path(os.path.join(L.OUT, "E75_Fire_D_var%d.wav" % n))
    takes.append(data)
gain = 10 ** (-0.3 / 20) / max(np.abs(t).max() for t in takes)
# In-game KwK 43 level, 2-200 m (DistanceCrossFade input 1): Random(Modulator vol 1.0-1.05 x SuperHeavy_1/2/3),
# cue volume 0.8. Mean over the three waves.
ref_game = float(np.mean([L.loudness(L.load("SuperHeavy_%d" % n) * 1.025 * 0.8) for n in (1, 2, 3)]))
info = {"gain_db": round(20 * np.log10(gain), 2), "ref_ingame_lufs": round(ref_game, 2), "waves": []}
for n, data in enumerate(takes, 1):
    master = data * gain
    L.write(os.path.join(OUT, "S_E75_Donnerschlag_%d.wav" % n), master)
    info["waves"].append(dict(n=n, peak_db=round(20 * np.log10(np.abs(master).max()), 2), lufs=round(L.loudness(master), 2)))
mean = np.mean([w["lufs"] for w in info["waves"]])
info["cue_volume"] = round(10 ** ((ref_game + 1.5 - mean) / 20), 3)
json.dump(info, open(os.path.join(OUT, "import.json"), "w"), indent=1)
print(json.dumps(info, indent=1))

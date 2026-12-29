"""Tints for the ground from the mean colours of the textures: every layer gets the red/blue, green/blue and brightness of WANT. Writes ground_tuning.json."""
import json, os
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
#            red/blue, green/blue, brightness (linear), strength of the relief
WANT = {"Burnt": (1.85, 1.38, 0.052, 0.75), "Grass": (1.92, 1.58, 0.058, 0.72), "Heath": (1.62, 1.18, 0.048, 0.75), "Field": (1.85, 1.38, 0.048, 0.70),
        "Slag": (1.62, 1.29, 0.050, 0.75), "Gravel": (1.60, 1.31, 0.066, 0.85), "Road": (1.66, 1.33, 0.082, 0.80), "Slate": (1.42, 1.24, 0.062, 0.95)}
lin = lambda c: np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
T = json.load(open(HERE + "/ground_tuning.json"))
T["layer_light"] = {"Vel" + n: v[2] for n, v in WANT.items()}          # vel_tone.py sets the roads against the ground beside them with it
means = {}
for name, (rb, gb, light, relief) in WANT.items():
    m = lin(np.asarray(Image.open("V:/RR_Velbert/terrain/texsrc/T_VEL_%s_D.png" % name).convert("RGB").resize((512, 512), Image.BOX), float) / 255).mean((0, 1))
    goal = np.array([rb, gb, 1.0]); goal *= light / (goal @ [.2126, .7152, .0722])
    T["vectors"]["Vel%s_Tint" % name] = [round(float(v), 3) for v in goal / m] + [relief]
    means["Vel" + name] = [round(float(v), 5) for v in m]
    print("%-7s mean %s light %.4f  tint %s" % (name, m.round(3), m @ [.2126, .7152, .0722], T["vectors"]["Vel%s_Tint" % name]))
T["means"] = means
T["scalars"].update(Ground_Detail=0.66, Ground_Drift=0.5)
json.dump(T, open(HERE + "/ground_tuning.json", "w"), indent=1)

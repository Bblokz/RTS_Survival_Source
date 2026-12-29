"""measure_gun.py <mesh name> [...] : first draft of guns/<mesh>.json from the vertices in the packed pose. Plain Python.
Look at the numbers and at the picture before you use them; see GUIDE.md. An existing file is only replaced with --force."""
import json, os, re, sys
import numpy as np
import posed
HERE = os.path.dirname(os.path.abspath(__file__)) + "/"
r = lambda v, n=2: [round(float(x), n) for x in v]


def measure(name):
    facts, poses, packed, ref = posed.load(name)
    everything = np.vstack(list(packed.values()))
    wheels = [b for b in packed if re.search(r"wheel|front(left|right)|rear(left|right)", b, re.I) and b != "Wheels"]
    rows = []
    for bone in wheels:
        low, high = packed[bone].min(0), packed[bone].max(0)
        rows.append({"bone": bone, "centre": (low + high) / 2, "radius": max(high[2] - low[2], high[0] - low[0]) / 2})
    lefts = sorted((w for w in rows if w["centre"][1] < 0), key=lambda w: w["centre"][0])
    rights = [w for w in rows if w["centre"][1] >= 0]
    axles = []
    for left in lefts:
        right = min(rights, key=lambda w: abs(w["centre"][0] - left["centre"][0]) + abs(w["centre"][2] - left["centre"][2]))
        bottom = left["centre"][2] - left["radius"]
        axles.append({"left_bone": left["bone"], "right_bone": right["bone"], "left_centre": r(left["centre"]),
                      "right_centre": r(right["centre"]), "radius": round((left["radius"] + right["radius"]) / 2, 2),
                      "role": "Fixed", "carries_weight": bool(bottom < 12)})
    tip = everything[everything[:, 0] < everything[:, 0].min() + 5]
    eye = (tip.min(0) + tip.max(0)) / 2
    axle_x = np.mean([(a["left_centre"][0] + a["right_centre"][0]) / 2 for a in axles if a["carries_weight"]]) if axles else 0
    radius = max((a["radius"] for a in axles), default=40)
    width = max((a["right_centre"][1] - a["left_centre"][1] for a in axles), default=120)
    height = everything[:, 2].max() - everything[:, 2].min()
    length = everything[:, 0].max() - everything[:, 0].min()
    return {"mesh": poses["mesh"].split(".")[0], "used_by": [g.split("/")[-1] for g in poses["guns"]],
            "packed_animation": poses["packed_animation"], "axles": axles, "tow_eye": r(eye),
            # A little of the weight hangs on the hook, as on a real gun.
            "centre_of_mass": r([axle_x + 0.08 * (eye[0] - axle_x), 0, radius * 1.2]),
            "hull_size": r([length * 0.7, width * 0.9, height * 0.6]), "drawbar_play": 0.0, "tuning": {}}


for name in [a for a in sys.argv[1:] if not a.startswith("--")]:
    path = HERE + "guns/" + name + ".json"
    if os.path.exists(path) and "--force" not in sys.argv:
        print("kept", path); continue
    spec = measure(name)
    json.dump(spec, open(path, "w"), indent=1)
    print(json.dumps(spec))

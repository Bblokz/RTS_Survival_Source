"""How far each husk reaches in all taken moments of all clips: prints the room that unit_common.py gives its bounds. Plain Python."""
import json

import numpy as np

from unit_common import ROOT

s, poses = json.load(open(ROOT + "Hosts/Soldier.json")), json.load(open(ROOT + "Hosts/SoldierPoses.json"))


def frame(rows):
    q = np.array(rows, float)
    x, y, z, w = (q[:, 3:7] / np.linalg.norm(q[:, 3:7], axis=1)[:, None]).T
    return np.stack([np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], -1), np.stack([2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], -1),
                     np.stack([2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)], -1)], 1), q[:, :3]


T, A = frame([b["world"] for b in s["bones"]])
for form in "ABC":
    d = json.load(open(ROOT + "Meshes/HuskSquad_%s.json" % form))
    p, w = np.array(d["lods"][0]["p"]), np.zeros((len(d["lods"][0]["p"]), len(T)))
    for i, row in enumerate(d["lods"][0]["w"]):
        for b, v in row:
            w[i, b] = v
    lo, hi = p.min(0), p.max(0)
    a, b = lo.copy(), hi.copy()
    for clip in poses.values():
        for moment in clip:
            t, at = frame(moment["bones"])
            q = sum(w[:, k, None] * ((p - A[k]) @ (t[k] @ T[k].T).T + at[k]) for k in np.nonzero(w.max(0))[0])
            a, b = np.minimum(a, q.min(0)), np.maximum(b, q.max(0))
    print(form, "rest", lo.round(), hi.round(), "all poses", a.round(), b.round(), "room above", np.ceil((b - hi) / 5) * 5, "below", np.ceil((lo - a) / 5) * 5, "radius", np.linalg.norm((b - a) / 2).round())

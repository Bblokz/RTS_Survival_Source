"""Places for `living` in map space -> V:/RR_Velbert/decoy/anchors.json. blender -b --factory-startup --python anchors.py"""
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kitlib as K  # noqa: E402
import decoy_kit as D  # noqa: E402
import decoy_layout as DL  # noqa: E402
import lie_kit as LK  # noqa: E402

FOUND = []
_picture = K.Wall.picture


def picture(self, name, t, z, w, h, *a, **q):
    p = self.at(t, z + h / 2, .1)
    FOUND.append((name, [float(v) for v in p], [float(v) for v in self.out], w, h))
    return _picture(self, name, t, z, w, h, *a, **q)


K.Wall.picture = picture


def place(at, p):
    """Stage metres (east, north, up) round a map point -> map centimetres."""
    return [round(at[0] + p[1] * 100, 1), round(at[1] + p[0] * 100, 1), round(at[2] + p[2] * 100, 1)]


def yaw(n):
    return round(math.degrees(math.atan2(n[0], n[1])), 1)


out = {"by": "decoy", "axes": "Unreal map space, cm: x north, y east, z with hilltop 900. yaw = outward normal. Heights count from the actor: seat them with the ground, as the actor.",
       "strips": "torn lower edges of the standing cloth: middle of the edge, length along the wall in cm; hang from there downwards or flap outwards", "dummies": {}, "lies": {}}
for lie in (1, 2, 3):
    walls = []
    for n in (1, 2, 3, 4):
        FOUND.clear()
        d = D.dummy(lie, n)
        d.build("Stand")
        at = DL.plot(lie, n)["at"]
        e = {"tag": "VEL_Dummy_%d_%d" % (lie, n), "kind": type(d).__name__.lower(), "at": at, "glow_windows": [], "strips": []}
        for name, p, o, w, h in FOUND:
            if name in ("glaze", "furnace", "arch", "gate", "lantern"):
                e["glow_windows"].append({"kind": name, "at": place(at, p), "yaw": yaw(o), "width": round(w * 100), "height": round(h * 100)})
        if isinstance(d, D.Gasometer):
            for i in range(5):
                a = -.9 + i * .45
                v = (math.sin(a), -math.cos(a))
                e["strips"].append({"at": place(at, (v[0] * (d.r + .2), v[1] * (d.r + .2), d.h * (.18 + .13 * (i * 2 % 5)))), "yaw": yaw(v), "length": 220})
            for i in range(8):
                a = 2 * math.pi * i / 8
                walls.append((e["tag"], [math.sin(a) * d.r, -math.cos(a) * d.r], (math.sin(a), -math.cos(a)), at))
        else:
            for side, w in d.walls(d.kit()).items():
                walls.append((e["tag"], [float(v) for v in (w.a + w.ax * w.L / 2)[:2]], [float(v) for v in w.out], at))
                for i in range(w.n):
                    if (i * 5 + n + lie) % 3 == 0:
                        t = (i + .5) * w.bay
                        e["strips"].append({"at": place(at, w.at(t, .55, .06)), "yaw": yaw(w.out), "length": round(w.bay * 80), "side": side})
        out["dummies"][e["tag"]] = e
    c = DL.CENTRE[lie]
    centre = (c[0], c[1], DL.HILL)
    k, pots = LK.yard(lie)
    e = {"tag": "VEL_Lie_%d" % lie, "at": list(centre), "stack_tops": [], "tar_pots": []}
    for i, (x, y) in enumerate(DL.CHIMNEYS):
        s, H = DL.S[lie], 22.0 if lie < 3 else 17.6
        e["stack_tops"].append({"at": place(centre, (x * s, y * s, H)), "radius": 45})
    for x, y, z, a in pots:
        q = place(centre, (x, y, z / 100))
        best = min(walls, key=lambda w: math.hypot(place(w[3], (*w[1], 0))[0] - q[0], place(w[3], (*w[1], 0))[1] - q[1]))
        e["tar_pots"].append({"at": q, "yaw_along": round(90 - a, 1), "length": 300, "near_wall_of": best[0], "wall_at": place(best[3], (*best[1], 0)), "wall_yaw": yaw(best[2])})
    out["lies"][e["tag"]] = e
json.dump(out, open("V:/RR_Velbert/decoy/anchors.json", "w"), indent=1)
print("ANCHORS", {k: (len(v["glow_windows"]), len(v["strips"])) for k, v in out["dummies"].items()}, {k: (len(v["stack_tops"]), len(v["tar_pots"])) for k, v in out["lies"].items()})

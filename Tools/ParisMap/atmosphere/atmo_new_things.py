"""Does a new small thing of a terrain round (YARD_, BELT_: only seen, no collision) stand in or before a fire or smoke?  Exact, on the triangles.
    bash run_cmdlet.sh <this file> new_things     writes Saved/Paris/atmo/things.json: the triangles of the kinds that lie near a place (reads only)
    python atmo_new_things.py                     the test"""
import json
import math
import os

GEN = "gen_r8"
SAVED = "D:/UE5Projects/RTS_Survival/Saved/Paris/"
DATA = json.load(open(SAVED + "terrain/%s/Coop_Paris_dress.json" % GEN))
SPOTS = json.load(open("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/atmosphere/atmo_spots.json"))
WIDE = {"Heavy": 350, "Shell": 150, "Wisp": 100}
PLACES = [(s["name"], *s["at"], WIDE[s["kind"]]) for s in SPOTS["smoke"]] + [("%s flame %d" % (f["key"], k), *q[:3], 90) for f in SPOTS["fires"] for k, q in enumerate(f["flames"])]
THINGS = [e for kind in ("yards", "belt") for e in DATA[kind]]


def near(place):
    return [e for e in THINGS if abs(e[1] - place[1]) < 1500 and -1500 < e[2] - place[2] < 2500]


def dump():
    import unreal
    out = {}
    for path in sorted({e[0] for p in PLACES for e in near(p)}):
        mesh, tris = unreal.load_asset(path), []
        for s in range(mesh.get_num_sections(0)):
            verts, index = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, s)[:2]
            tris += [[[verts[index[k + q]].x, verts[index[k + q]].y, verts[index[k + q]].z] for q in range(3)] for k in range(0, len(index), 3)]
        out[path] = tris
        unreal.log_warning("PARATMO %s triangles %d" % (path.rsplit("/", 1)[1], len(tris)))
    json.dump(out, open(SAVED + "atmo/things.json", "w"))
    unreal.log_warning("PARATMO DONE")


def test():
    import numpy as np
    import atmo_replan as r
    shapes = {k: np.array(v, float) for k, v in json.load(open(SAVED + "atmo/things.json")).items()}

    def body(e):
        t, c, s = shapes[e[0]] * e[5], math.cos(math.radians(e[4])), math.sin(math.radians(e[4]))
        return dict(name=e[0].rsplit("/", 1)[1], tris=np.stack([e[1] + t[..., 0] * c - t[..., 1] * s, e[2] + t[..., 0] * s + t[..., 1] * c, e[3] + t[..., 2]], axis=-1))
    roofs = [body(e) for e in THINGS if "RoofFall" in e[0] and e[0] in shapes]
    found = sum(r.hits([b], (*b["tris"][len(b["tris"]) // 2].mean(0)[:2], 3000.0), (0, 0, -4000.0)) is not None for b in roofs)
    print("control: rays from above find %d of %d fallen roofs" % (found, len(roofs)))
    bad = 0
    for name, x, y, z, wide in PLACES:
        for b in map(body, near((name, x, y, z))):
            low, high = b["tris"].reshape(-1, 3).min(0), b["tris"].reshape(-1, 3).max(0)
            over = [r.hits([b], (x + q * wide * math.cos(k * math.pi / 4), y + q * wide * math.sin(k * math.pi / 4), z + 1500.0), (0, 0, -1500.0)) for q in (0.0, 0.5, 1.0) for k in range(8 if q else 1)]
            over = [1500.0 * (1 - w) for w in over if w is not None]
            before = [up for up in (30.0, 150.0, 300.0) if r.hits([b], (x, y, z + up), (0.0, 2650.0, 4240.0)) is not None]
            if over or before:
                bad += 1
                print("%s: %s %s%s (from z %.0f to %.0f, source at %.0f)" % (name, b["name"], "stands up to %.0f cm over the source " % max(over) if over else "", "hides it from the camera at +%s" % before if before else "", low[2], high[2], z))
    print("%d places, %d with a new thing in or before them" % (len(PLACES), bad))


if __name__ == "__main__":
    try:
        import unreal  # noqa: F401
    except ImportError:
        test()
    else:
        dump()

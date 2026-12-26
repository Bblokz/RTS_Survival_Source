"""Shape of the drifting ground fog of Paris: two soft cloths that follow the ground (plain python, no editor).
    python atmo_fog_gen.py     -> Saved/Paris/atmo/fog/SM_ParisAtmo_Fog_Low.fbx, _High.fbx, fog.json, fog_plan.png
Berlin uses flat squares of 80 m.  Paris has a river bed 4.8 m under the streets, so a flat square would cut the quay walls with a hard line.  Each cloth is one
mesh with a point every 4 m; it lies a fixed height over the ground and sinks over the quays into the bed.  U = how thick the fog is there, V = how violet.
Triangles without fog are left out, so they cost nothing.  At most the two cloths lie over each other.
Thick: river bed, quays, ruined blocks, ring round the nests.  Thin: bases, crowns, nests themselves, bridge decks, main roads, resource fields."""
import json
import math
import os
import subprocess
import sys

import numpy as np
from PIL import Image

import atmo_place as p

OUT = p.SAVED + ("fog_try/" if "try" in sys.argv else "fog/")      # try: for the TMP_ meshes of atmo_build.py only=fogtryshape
GROUND = p.ROOT + "Saved/Paris/terrain/%s/Coop_Paris_layout.json"
GEN = "gen_r7a"                      # the ground of the saved map; set it to the newest terrain folder after EVERY terrain build whose heights changed
STEP, X0, X1, Y0, Y1 = 400.0, -26000.0, 26000.0, -38800.0, 38800.0
HEIGHT = {"Low": (300.0, 260.0), "High": (650.0, 430.0)}        # over the streets, over the river bed; both stay under the bridge decks (z 0)
LEAST = 0.03
BLENDER = "D:/Blender/BlenderSoftware/5/Blender5.0.exe"


def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def blur(image, radius):
    """Three box blurs, radius in points."""
    for _ in range(3):
        for axis in (0, 1):
            pad = [(0, 0), (0, 0)]
            pad[axis] = (radius + 1, radius)
            c = np.cumsum(np.pad(image, pad, mode="edge"), axis=axis)
            n = image.shape[axis]
            image = (c.take(range(2 * radius + 1, 2 * radius + 1 + n), axis=axis) - c.take(range(0, n), axis=axis)) / (2 * radius + 1)
    return image


def to_line(X, Y, points):
    best = np.full(X.shape, 1.0e9)
    for (ax, ay), (bx, by) in zip(points, points[1:]):
        dx, dy = bx - ax, by - ay
        t = np.clip(((X - ax) * dx + (Y - ay) * dy) / max(dx * dx + dy * dy, 1.0), 0.0, 1.0)
        best = np.minimum(best, np.hypot(X - ax - t * dx, Y - ay - t * dy))
    return best


def ground(X, Y):
    layout = json.load(open(GROUND % GEN))
    lay = layout["landscape"]
    h = (np.fromfile(layout["files"]["height"], dtype="<u2").reshape(lay["verts_y"], lay["verts_x"]) - 32768.0) * 100.0 / 128.0
    i = np.clip(np.rint((X - lay["corner"][0]) / lay["quad_cm"]).astype(int), 0, lay["verts_x"] - 1)
    j = np.clip(np.rint((Y - lay["corner"][1]) / lay["quad_cm"]).astype(int), 0, lay["verts_y"] - 1)
    return h[j, i], h


def highest_near(z, r):
    """The highest ground within r points: the cloth may never sink under a quay edge."""
    out = z.copy()
    for a in range(-r, r + 1):
        for b in range(-r, r + 1):
            out = np.maximum(out, np.roll(np.roll(z, a, 0), b, 1))
    return out


def fields():
    layout = json.load(open(p.LAYOUT, encoding="utf-8"))
    xs, ys = np.arange(X0, X1 + 1, STEP), np.arange(Y0, Y1 + 1, STEP)
    X, Y = np.meshgrid(xs, ys)
    z, _ = ground(X, Y)
    top = blur(highest_near(z, 2), 1)
    bed = np.clip(-top / 480.0, 0.0, 1.0)                      # 1 over the river bed, 0 on the streets
    # houses: every ruin gives its block fog
    blocks = np.zeros(X.shape)
    for a in json.load(open(p.SAVED + "map.json")):
        if a["cls"].startswith(("BP_ParisHaus_", "BP_ParisHeap_")):
            much = 0.55 if a["cls"].startswith("BP_ParisHeap_") else 1.0          # heaps lie on open ground
            blocks = np.maximum(blocks, much - much * smooth(600.0, 3800.0, np.hypot(X - a["box"][0], Y - a["box"][1])))
    blocks = blur(blocks, 2)
    river = next(r for r in layout["regions"] if r["id"] == "seine_banks")
    quay = 1.0 - smooth(river["width"] / 2, river["width"] / 2 + 1900.0, to_line(X, Y, river["line"]))
    thick = np.maximum.reduce([0.36 + 0.0 * X, 0.86 * blocks, 0.70 * quay, 0.70 * bed])
    violet = np.zeros(X.shape)
    for f in layout["features"]:                               # the ring round the nests
        if f.get("paris") in ("nest", "heart"):
            d = np.hypot(X - f["at"][0], Y - f["at"][1])
            thick = np.maximum(thick, 0.72 * (1.0 - smooth(2000.0, 5400.0, d)))
            violet = np.maximum(violet, 1.0 - smooth(1500.0, 4200.0, d))
    street = 1.0 - bed                                         # the cuts for roads, circles and decks belong to the street level; the fog in the bed runs on under the bridges
    for road in layout["paths"]:
        if road["kind"] == "causeway":                         # the infantry path in the bed: a thinner lane, so a squad stays easy to see
            thick = thick * (1.0 - 0.60 * (1.0 - smooth(350.0, 1300.0, to_line(X, Y, road["points"]))))
        if road["kind"] != "road" or road["id"] == "bir":
            continue
        side = 0.45 if road["id"].startswith("quay") else 0.66
        thick = thick * (1.0 - side * street * (1.0 - smooth(road["width"] / 2 - 100.0, road["width"] / 2 + 900.0, to_line(X, Y, road["points"]))))
    for f in layout["features"]:
        d, kind = np.hypot(X - f["at"][0], Y - f["at"][1]), f["kind"]
        cut = {"player_start": (0.86, 5200.0, 10400.0), "enemy_base": (0.72, 3800.0, 8400.0), "capture": (0.85, 1700.0, 5400.0), "poi": (0.60, 600.0, 3200.0),
               "resource": (0.62, 900.0, 4600.0)}.get(kind)
        if kind == "bridge":
            line = f.get("spine") or [[f["at"][0] + s * f["length"] / 2 * math.cos(math.radians(f["bearing"])), f["at"][1] + s * f["length"] / 2 * math.sin(math.radians(f["bearing"]))] for s in (-1, 1)]
            thick = thick * (1.0 - 0.85 * street * (1.0 - smooth(f["width"] / 2 + 200.0, f["width"] / 2 + 1500.0, to_line(X, Y, line))))
        elif cut:
            only_street = street if f.get("paris") == "metro" else 1.0
            thick = thick * (1.0 - cut[0] * only_street * (1.0 - smooth(cut[1], cut[2], d)))
    edge = np.minimum(np.minimum(X - X0, X1 - X), np.minimum(Y - Y0, Y1 - Y))
    thick = thick * smooth(0.0, 2600.0, edge)
    return dict(X=X, Y=Y, z=z, top=top, bed=bed, thick=np.clip(thick, 0, 1), violet=violet * thick.clip(0, 1) ** 0.5)


def cloth(f, level):
    street, bed = HEIGHT[level]
    Z = f["top"] + street + (bed - street) * f["bed"]
    t = f["thick"] if level == "Low" else f["thick"] * smooth(0.22, 0.5, f["thick"])      # the upper cloth only where the fog is thick enough to be worth it
    ny, nx = Z.shape
    index = np.arange(ny * nx).reshape(ny, nx)
    a, b, c, d = index[:-1, :-1], index[:-1, 1:], index[1:, 1:], index[1:, :-1]
    keep = np.maximum.reduce([t[:-1, :-1], t[:-1, 1:], t[1:, 1:], t[1:, :-1]]) > LEAST
    quads = np.stack([q[keep] for q in (a, b, c, d)], axis=1)
    used, new = np.unique(quads, return_inverse=True)
    pick = lambda q: q.reshape(-1)[used]                        # noqa: E731
    return dict(v=np.stack([pick(f["X"]), pick(f["Y"]), pick(Z)], axis=1), t=pick(np.where(t > LEAST, t, 0.0)), violet=pick(f["violet"]), quads=new.reshape(-1, 4))


def main():
    os.makedirs(OUT, exist_ok=True)
    f = fields()
    note = {}
    for level in HEIGHT:
        m = cloth(f, level)
        np.savez(OUT + level + ".npz", **m)
        note[level] = dict(points=len(m["v"]), quads=len(m["quads"]), low=m["v"].min(0).round(1).tolist(), high=m["v"].max(0).round(1).tolist(), area_m2=len(m["quads"]) * 16,
                           sample=[[*m["v"][k].round(1).tolist(), round(float(m["t"][k]), 4), round(float(m["violet"][k]), 4)] for k in [*np.linspace(0, len(m["v"]) - 1, 7).astype(int), int(m["violet"].argmax()), int(m["t"].argmax())]])
    # what the look depends on, checked here: never under the ground, under the decks over the bed
    Zl = f["top"] + HEIGHT["Low"][0] + (HEIGHT["Low"][1] - HEIGHT["Low"][0]) * f["bed"]
    Zh = f["top"] + HEIGHT["High"][0] + (HEIGHT["High"][1] - HEIGHT["High"][0]) * f["bed"]
    note["ground"] = GEN
    note["check"] = dict(low_over_ground_min=round(float((Zl - f["z"]).min())), high_in_bed_max=round(float(Zh[f["bed"] > 0.98].max())), bed_share=round(float((f["bed"] > 0.98).mean()), 3),
                         mean_thickness=round(float(f["thick"].mean()), 3))
    json.dump(note, open(OUT + "fog.json", "w"), indent=1)
    print(json.dumps(note["check"]), {k: (note[k]["points"], note[k]["quads"]) for k in HEIGHT})
    t, v = f["thick"], f["violet"]
    pic = np.stack([40 + 190 * t - 25 * v, 44 + 190 * t - 70 * v, 50 + 200 * t], axis=-1).clip(0, 255).astype(np.uint8)
    Image.fromarray(pic.transpose(1, 0, 2)[::-1]).resize((pic.shape[0] * 7, pic.shape[1] * 7), Image.BILINEAR).save(OUT + "fog_plan.png")
    if "nomesh" not in sys.argv:
        r = subprocess.run([BLENDER, "-b", "--factory-startup", "--python-exit-code", "1", "-P", os.path.dirname(os.path.abspath(__file__)) + "/atmo_fog_fbx.py", "--", OUT], capture_output=True, text=True)
        print("\n".join(x for x in r.stdout.splitlines() if "FOG" in x or "Error" in x), "blender exit", r.returncode)


if __name__ == "__main__":
    main()

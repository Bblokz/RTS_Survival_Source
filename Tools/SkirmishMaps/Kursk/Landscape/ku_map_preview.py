"""Offline preview of the real SK_Kursk ground: the maths of ku_landscape_preview.py on the heights and paint that
ku_terrain_gen.py wrote, with the colours of ku_light.GROUND. No Unreal process.

    python ku_map_preview.py <tag> [--terrain folder] [--views a,b] [--size 90]     # one crop per view, <tag>_<view>.png
    python ku_map_preview.py <tag> --whole                                          # the whole play area, 0.35 m a pixel

Crops are straight down, north up, about what the player sees at full zoom-out (90 m wide). Props, water, roads' own meshes
and decals are not drawn: this is for judging the ground's layers.
"""
import argparse
import ast
import json
import math
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import ku_landscape_preview as PV  # noqa: E402

KU, P = PV.KU, PV.P
SAVED = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Kursk/"
OUT = SAVED + "agents/landscape/map"
VIEWS = {"hill_west": (-17, -203), "slope_west": (-25, -255), "field": (-88, 169), "field_edge": (-34, 150), "strip": (26, -318), "ford_west": (-137, -219),
         "stream": (-150, -270), "trench": (-31, -161), "road": (-60, -70), "burns": (-15, -122), "rdx": (-273, -227),
         "ramp": (-67, -139), "track": (-60, 80), "open": (-105, 90), "crater": (-60, 28), "farm": (111, -310),
         "mine": (-268, -68), "rdx_home": (-260, -222), "old_crater": (76, -126), "old_field": (138, -38), "gunpit": (-145, -106), "village": (0, 0), "ford_w": (-46, -76), "ford_c": (0, 0)}


def ground_values():
    """GROUND of ku_light.py, read as text: that module imports unreal."""
    text = open(os.path.join(HERE, "..", "..", "ku_light.py"), encoding="utf-8").read()
    for node in ast.parse(text).body:
        if isinstance(node, ast.Assign) and node.targets[0].id == "GROUND":
            return ast.literal_eval(node.value)
    raise RuntimeError("ku_light.py has no GROUND table")


for _k, _v in ground_values().items():
    if _k in P:
        P[_k] = _v
for _n, _row in KU.P.items():                         # the synthetic patch turned the fields; here they are the map's own
    if _n.startswith("KU_StubbleField"):
        P[_n] = _row[0]


class MapPatch(PV.Patch):
    """x north, y east in metres, 0 at the map's centre; arrays are [y, x] like the landscape's raw files."""

    def __init__(self, folder):
        lay = json.load(open(os.path.join(folder, "KU_layout.json")))
        n = lay["landscape"]["verts_x"]
        self.half = (n - 1) / 2.0
        raw = np.fromfile(os.path.join(folder, "KU_height.raw"), "<u2").reshape(n, n)
        self.z = ((raw.astype(np.float32) - 32768.0) / 128.0).astype(float)
        gy, gx = np.gradient(self.z)
        self.normal = np.stack([-gx, -gy, np.ones_like(self.z)], -1)
        self.normal /= np.linalg.norm(self.normal, axis=-1, keepdims=True)
        w = np.stack([np.fromfile(os.path.join(folder, "KU_layer_%s.raw" % k), np.uint8).reshape(n, n) for k in KU.LAYERS], -1)
        self.w = w / 255.0
        self.lit = np.ones_like(self.z)
        self.tiles = json.load(open(os.path.join(folder, "KU_dress.json")))["water"]

    def at(self, field, x, y):
        return PV.Patch.at(self, field, x + self.half, y + self.half)


# the map's sun: from the west north west (light travels along yaw 118), 25 degrees up
SUN = PV.direction(25.0, 298.0)


def crop(patch, cx, cy, size, px):
    n = int(size / px)
    rows, cols = np.mgrid[0:n, 0:n].astype(float)
    x, y = cx + size / 2 - (rows + 0.5) * px, cy - size / 2 + (cols + 0.5) * px      # north up, east right
    PV.SUN = SUN
    keys = list(KU.TEXTURES)
    for k in keys:
        PV.tex(k)
    from concurrent.futures import ThreadPoolExecutor
    view = np.broadcast_to(np.array([0.0, 0.0, 1.0]), (n, n, 3))

    def band(b):
        xx, yy = x[b], y[b]
        z, nv = patch.at(patch.z, xx, yy), patch.at(patch.normal, xx, yy)
        nv = nv / np.linalg.norm(nv, axis=-1, keepdims=True)
        c, r, nn, _m = PV.material(xx.astype(np.float32), yy.astype(np.float32), z, nv, patch.at(patch.w, xx, yy), np.full(xx.shape, px))
        out = PV.light(c, r, nn, nv, np.ones(xx.shape), view[b])
        sheet = np.zeros(z.shape, bool)                                         # water lies only where the map has a tile of it
        for wx, wy, lx, ly, _yaw in patch.tiles:
            sheet |= (np.abs(xx - wx / 100.0) <= lx / 200.0) & (np.abs(yy - wy / 100.0) <= ly / 200.0)
        wet = (z < -0.55) & sheet
        return PV.lerp(out, np.array([0.050, 0.075, 0.055]) * np.ones_like(out), wet * 0.9)
    with ThreadPoolExecutor(8) as pool:
        parts = list(pool.map(band, np.array_split(np.arange(n), max(1, n // 60))))
    return PV.develop(np.concatenate(parts))


def main():
    a = argparse.ArgumentParser()
    a.add_argument("tag")
    a.add_argument("--terrain", default=SAVED + "terrain")
    a.add_argument("--views", default=",".join(VIEWS))
    a.add_argument("--size", type=float, default=90.0)
    a.add_argument("--px", type=float, default=0.12)
    a.add_argument("--whole", action="store_true")
    a = a.parse_args()
    os.makedirs(OUT, exist_ok=True)
    patch = MapPatch(a.terrain)
    if a.whole:
        crop(patch, 0, 0, 690.0, 0.36).save("%s/%s_whole.png" % (OUT, a.tag))
        return
    tiles = []
    for name in a.views.split(","):
        img = crop(patch, *VIEWS[name], a.size, a.px)
        img.save("%s/%s_%s.png" % (OUT, a.tag, name))
        tiles.append(img.resize((480, 480), Image.LANCZOS))
    cols = 4
    sheet = Image.new("RGB", (cols * 480, math.ceil(len(tiles) / cols) * 480))
    for i, t in enumerate(tiles):
        sheet.paste(t, (i % cols * 480, i // cols * 480))
    sheet.save("%s/%s_sheet.jpg" % (OUT, a.tag), quality=90)


if __name__ == "__main__":
    main()

"""The dry Vistula of Ger_Warschau in one place: channels, crossings, slipways, quay line, wrecks, piers, and the landscape's height under them.
Everything of the River package is built from this file. The bed itself belongs to Tools/WarsawMap/terrain/warsaw_terrain_gen.py.

    import river_line as RL
    RL.ground_z(X, Y)        # numpy arrays or numbers, map cm -> landscape height in cm (terrain's height file)
    python river_line.py     # prints the facts, writes Saved/Warsaw/river/plan.png

Reads MapDesigner/Warsaw/warsaw_C.layout.json for positions and Saved/Warsaw/terrain/gen_r2/ (WARSAW_GEN) for heights. +X north, +Y east, cm. off = y - centre line.
"""
import json
import math
import os

import numpy as np

ROOT = "D:/UE5Projects/RTS_Survival/"
GEN = ROOT + "Saved/Warsaw/terrain/" + os.environ.get("WARSAW_GEN", "gen") + "/"            # the generator folder the map is built from
TERRAIN = json.load(open(GEN + "Ger_Warschau_layout.json"))
BREACHES = json.load(open(GEN + "ground_profile.json"))["quay_breaches_x"]
BREACH_HALF = 420.0
LAYOUT = json.load(open(ROOT + "MapDesigner/Warsaw/warsaw_C.layout.json"))
FEAT = {f["id"]: f for f in LAYOUT["features"]}
REG = {r["id"]: r for r in LAYOUT["regions"]}
RIVER = [(-45000, 12500), (-33000, 11500), (-20000, 10600), (-8000, 9000), (5000, 6500), (18000, 2500), (33000, -3000), (45000, -7000)]
BED, ISLAND = -300.0, -100.0
SLUDGE_Z = -340.0               # sludge surface: 40 cm below the bed
WALL_FACE = -6540.0             # visible face of the quay wall; terrain drops 0 -> -300 between offsets -6800 and -6670
DECK_END = 1250.0               # a crossing's deck ends this far from the channel's middle and lies on the ground there
APRON = 260.0                   # after that it dips into the ground


def _smooth(pts, n=2):
    for _ in range(n):
        out = [pts[0]]
        for a, b in zip(pts[:-1], pts[1:]):
            out += [(a[0] * .75 + b[0] * .25, a[1] * .75 + b[1] * .25), (a[0] * .25 + b[0] * .75, a[1] * .25 + b[1] * .75)]
        pts = out + [pts[-1]]
    return pts


CHANNEL = {"W": _smooth([tuple(p) for p in REG["sludge_w"]["line"]]), "E": [tuple(p) for p in REG["sludge_e"]["line"]]}


def yc(x):
    return np.interp(x, [p[0] for p in RIVER], [p[1] for p in RIVER])


def _seg_dist(X, Y, pts, closed=False):
    X, Y = np.asarray(X, float), np.asarray(Y, float)
    best = np.full(np.broadcast(X, Y).shape, 1e12)
    pairs = list(zip(pts, pts[1:])) + ([(pts[-1], pts[0])] if closed else [])
    for a, b in pairs:
        dx, dy = b[0] - a[0], b[1] - a[1]
        t = np.clip(((X - a[0]) * dx + (Y - a[1]) * dy) / (dx * dx + dy * dy), 0, 1)
        best = np.minimum(best, (X - a[0] - t * dx) ** 2 + (Y - a[1] - t * dy) ** 2)
    return np.sqrt(best)


def _inside(X, Y, poly):
    X, Y = np.asarray(X, float), np.asarray(Y, float)
    hit = np.zeros(np.broadcast(X, Y).shape, bool)
    for a, b in zip(poly, poly[1:] + poly[:1]):
        if a[1] == b[1]:
            continue
        hit ^= ((a[1] > Y) != (b[1] > Y)) & (X < (b[0] - a[0]) * (Y - a[1]) / (b[1] - a[1]) + a[0])
    return hit


def channel_dist(X, Y):
    return np.minimum(_seg_dist(X, Y, CHANNEL["W"]), _seg_dist(X, Y, CHANNEL["E"]))


def ss(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


_CON = {c["id"]: [tuple(p) for p in c["polygon"]] for c in LAYOUT["elevation"]["contours"]}
ISL_FOOT, ISL_TOP = _CON["c_isl_foot"], _CON["c_isl_top"]


_H = None


def ground_z(X, Y):
    """Landscape height (cm) from terrain's generator file, bilinear."""
    global _H
    lay = TERRAIN["landscape"]
    if _H is None:
        _H = (np.fromfile(TERRAIN["files"]["height"], "<u2").reshape(lay["verts_y"], lay["verts_x"]).astype(float) - 32768.0) / 1.28
    fx = np.clip((np.asarray(X, float) - lay["corner"][0]) / 100.0, 0, lay["verts_x"] - 1.001)
    fy = np.clip((np.asarray(Y, float) - lay["corner"][1]) / 100.0, 0, lay["verts_y"] - 1.001)
    i, j = np.floor(fx).astype(int), np.floor(fy).astype(int)
    tx, ty = fx - i, fy - j
    return (_H[j, i] * (1 - tx) + _H[j, i + 1] * tx) * (1 - ty) + (_H[j + 1, i] * (1 - tx) + _H[j + 1, i + 1] * tx) * ty


# ---- crossings ---------------------------------------------------------------------------------------------------------------
KIND = {"ford_e": ("PragaFord", "yyyy", "E"), "ford_e2": ("RaftChain", "yynn", "E"), "cr_n": ("BargeBridge", "yyyy", "W"),
        "cr_m": ("PontoonWreck", "yynn", "W"), "cr_s": ("CzerniakowFord", "yyyy", "W")}
CROSS = {}
for _id, (_name, _rule, _ch) in KIND.items():
    _f = FEAT[_id]
    CROSS[_name] = {"id": _id, "at": tuple(map(float, _f["at"])), "bearing": float(_f["bearing"]), "width": float(_f["width"]), "rule": _rule, "channel": _ch}
for _c in CROSS.values():                       # local +u runs west (the bearing); the ends are where the deck leaves the trough
    _a = math.radians(_c["bearing"])
    _c["dir"] = (math.cos(_a), math.sin(_a))
    _c["ends"] = []
    for _s in (-1, 1):                          # east, west
        _u = 0.0
        while min(float(_seg_dist(_c["at"][0] + _s * _u * _c["dir"][0] + _k * _c["width"] / 2 * -_c["dir"][1],
                                  _c["at"][1] + _s * _u * _c["dir"][1] + _k * _c["width"] / 2 * _c["dir"][0], CHANNEL[_c["channel"]])) for _k in (-1, 0, 1)) < DECK_END:
            _u += 10.0
        _c["ends"].append(_s * _u)
SLIPS = {}
for _id, _cn in (("slip_n", "BargeBridge"), ("slip_m", "PontoonWreck"), ("slip_s", "CzerniakowFord")):
    _f, _c = FEAT[_id], CROSS[_cn]
    _u = _c["ends"][1]
    _foot = (_c["at"][0] + _u * _c["dir"][0], _c["at"][1] + _u * _c["dir"][1])
    _top = tuple(map(float, _f["path"][1]))
    SLIPS[_cn] = {"id": _id, "foot": _foot, "top": _top, "width": float(_f["width"]), "length": math.hypot(_top[0] - _foot[0], _top[1] - _foot[1])}


def cross_xy(c, u, v):
    """Local (u west, v to its left seen from above in map axes) -> map."""
    return c["at"][0] + u * c["dir"][0] - v * c["dir"][1], c["at"][1] + u * c["dir"][1] + v * c["dir"][0]


# ---- things that stand in the bed ----------------------------------------------------------------------------------------------
STEAMER = dict(at=tuple(REG["steamer"]["rect"]["at"]), size=tuple(REG["steamer"]["rect"]["size"]), yaw=REG["steamer"]["rect"]["yaw"])
HULLS = {k: dict(at=tuple(v["at"]), yaw=v["yaw"], length=v["length"]) for k, v in FEAT.items() if v.get("wa") == "wreck"}
BOATS = tuple(FEAT["boats"]["at"])


def piers():
    """Stumps of the two bridges, as the look picture places them: {"N": [(x, y, yaw along the bridge, index)]}; none stands in a trough."""
    out = {}
    for tag, key in (("N", "remains_1"), ("S", "remains_2")):
        a, b = FEAT[key]["at"], FEAT[key]["to"]
        yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
        out[tag] = [(a[0] + (b[0] - a[0]) * i / 8, a[1] + (b[1] - a[1]) * i / 8, yaw, i) for i in range(9)]
        out[tag] = [p for p in out[tag] if channel_dist(p[0], p[1]) > 950 + 230]
    return out


def quay_line(step=100.0, x0=-33000.0, x1=33000.0):
    return [(x, float(yc(x)) + WALL_FACE) for x in np.arange(x0, x1 + 1, step)]


def resample(pts, step):
    acc = [0.0]
    for a, b in zip(pts, pts[1:]):
        acc.append(acc[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
    n = max(1, round(acc[-1] / step))
    s = np.linspace(0, acc[-1], n + 1)
    return [(float(np.interp(v, acc, [p[0] for p in pts])), float(np.interp(v, acc, [p[1] for p in pts])), float(v)) for v in s]


def main():
    from PIL import Image, ImageDraw
    out = ROOT + "Saved/Warsaw/river/"
    for n, c in CROSS.items():
        ex = [cross_xy(c, u, 0) for u in c["ends"]]
        print("%-15s at %s width %4d ends u %s ground there %s" % (n, c["at"], c["width"], [round(u) for u in c["ends"]], [round(float(ground_z(*p))) for p in ex]))
    for n, s in SLIPS.items():
        print("slip %-15s foot (%d, %d) z %.0f top %s length %.0f width %d" % (n, *s["foot"], ground_z(*s["foot"]), s["top"], s["length"], s["width"]))
    print("piers", {k: [(round(p[0]), round(p[1]), p[3]) for p in v] for k, v in piers().items()})
    xs, ys = np.arange(-31000, 31001, 100.0), np.arange(-8000, 20001, 100.0)
    X, Y = np.meshgrid(xs, ys, indexing="ij")
    Z = ground_z(X, Y)
    g = ((Z + 420) / 440 * 235 + 20)[::-1]
    im = Image.fromarray(g.clip(0, 255).astype(np.uint8)).convert("RGB")
    d = ImageDraw.Draw(im)
    px = lambda x, y: ((y + 8000) / 100, (31000 - x) / 100)
    for kind, col in (("null", (60, 120, 90)), ("light", (90, 90, 255)), ("infantry", (255, 0, 255))):
        for b in TERRAIN["nav"][kind]:
            a = math.radians(b[6])
            d.polygon([px(b[0] + sx * b[2] * math.cos(a) - sy * b[3] * math.sin(a), b[1] + sx * b[2] * math.sin(a) + sy * b[3] * math.cos(a)) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))], outline=col)
    for c in CROSS.values():
        d.polygon([px(*cross_xy(c, u, v)) for u, v in ((c["ends"][0], -c["width"] / 2), (c["ends"][1], -c["width"] / 2), (c["ends"][1], c["width"] / 2), (c["ends"][0], c["width"] / 2))], outline=(255, 200, 0))
    for h in list(HULLS.values()) + [dict(at=STEAMER["at"], yaw=STEAMER["yaw"], length=4500)]:
        a, l, w = math.radians(h["yaw"]), h["length"] / 2, 225 if h["length"] < 4000 else 500
        d.polygon([px(h["at"][0] + sx * l * math.cos(a) - sy * w * math.sin(a), h["at"][1] + sx * l * math.sin(a) + sy * w * math.cos(a)) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))], outline=(255, 90, 60))
    for v in piers().values():
        for p in v:
            q = px(p[0], p[1])
            d.ellipse([q[0] - 5, q[1] - 5, q[0] + 5, q[1] + 5], outline=(120, 200, 255))
    for t in LAYOUT["paths"]:
        if t.get("wa") == "raid":
            d.line([px(*p) for p in t["points"]], fill=(255, 0, 0))
    q = px(*BOATS)
    d.ellipse([q[0] - 9, q[1] - 9, q[0] + 9, q[1] + 9], outline=(255, 255, 255))
    im.resize((im.width * 3, im.height * 3), 1).crop((0, 0, im.width * 3, im.height * 3)).save(out + "plan.png")
    print("bed grid", Z.shape, "min", Z.min(), "max", Z.max())


if __name__ == "__main__":
    main()

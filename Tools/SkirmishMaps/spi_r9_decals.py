"""r9 (owner 2026-12-10, "Yes, whole map"): r8's denser ruin / road decal recipe over the whole of SK_Spreeinsel.

Offline. Reads r9/dump.json + r9/heights.r16 (spi_r9_live.dump_all) and the layout, writes r9/plan.json (+ a plot).
- roads: every sett lane, kerb-side concrete debris + rubble-atlas cells every 7-12 m (the map had 14-26 m);
- ruins: every BP_BerlinRuin_* piece left in the map: wall-base strips, soot in the shells, a camera-side pad strip;
- a candidate is dropped if the canal is under it, it sits on a rail / in the mine pit / on a resource node, capture
  or HQ, or it lands on a decal already there (existing ones and the ones placed before it);
- 180 degree symmetry: the canonical half is y < 0. A lane and its _N twin, and a ruin and its twin (same piece within
  80 cm of (-x, -y)) share one draw, placed on both halves or on neither. A ruin the owner removed on one half keeps
  its decals on the other half only (the halves are no longer exact twins).
"""
import json
import math
import random
import sys

import numpy as np

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
import spi_terrain_gen as T  # noqa: E402

ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Spreeinsel/"
R9 = ROOT + "r9/"
LOCAL_MI = "/Game/RTS_Survival/Maps/Skirmish/SK_Spreeinsel/MI_SPI_"
RUB = T.RUB
CORNER = -40950.0
LIMIT = 29500.0


def pack(path):
    if path.startswith(T.PACK):
        return LOCAL_MI + path.rsplit("/", 1)[1].replace("MI_Decal_", "Decal_")
    return path


PAD_MATS = [RUB + "08_CharredTimber", RUB + "01_BrickHeapSpread", pack(T.PACK + "Concrete/MI_Decal_Concrete_Scatter_01"),
            pack(T.PACK + "Concrete/MI_Decal_Concrete_Scatter_02"), pack(T.PACK + "Scorched/MI_Decal_Scorched_Dirt_Debris_01"),
            pack(T.PACK + "Concrete_Bricks/MI_Decal_Crater_Bricks_Debris_01")]
BASE_MATS = [RUB + "02_MasonryStrip", RUB + "02_MasonryStrip", RUB + "06_RoofTiles", RUB + "07_SlateShards",
             RUB + "13_SteelScrap", RUB + "15_GritSpill", RUB + "08_CharredTimber",
             pack(T.PACK + "Concrete/MI_Decal_Concrete_Debris_04")]
STREET_MATS = list(T.DEBRIS_DECALS)
STREET_CELLS = ["00_BrickSpillFan", "01_BrickHeapSpread", "04_PlasterDust", "11_SettsTornUp", "12_PavingSlabs",
                "15_GritSpill"]


# ------------------------------------------------------------------------------------------------------ world data
class World:
    def __init__(self):
        d = json.load(open(R9 + "dump.json"))
        self.acts, self.lanes = d["actors"], d["lanes"]
        h = np.fromfile(R9 + "heights.r16", np.uint16).astype(np.float64)
        self.Z = ((h - 32768.0) * 100.0 / 128.0).reshape(820, 820)          # rows j (y), cols i (x)
        lay = json.load(open(ROOT + "terrain/SPI_layout.json"))
        self.rails = [np.asarray(p, float) for p in lay["rail_lines"] + lay["mine_rails"] + lay["depot_tracks"]]
        for k in ("s", "n"):
            th = lay["depot_throat"].get(k, {})
            if "lead" in th:
                self.rails.append(np.asarray([q[:2] for q in th["lead"]], float))
        self.mine = lay["mine"]["centre"], lay["mine"]["wall_r"] + 300.0
        self.discs = []
        for f in lay["features"]:
            if not f["points"]:
                continue
            x, y = f["points"][0]
            r = {"resource": 950.0, "capture": 1300.0, "player_start": 2600.0}.get(f["kind"])
            if r:
                self.discs.append((x, y, r))
        self.decals = [(a["x"], a["y"], 0.25 * (a["decal"][1] + a["decal"][2])) for a in self.acts if "decal" in a]
        self.ruins = []
        for a in self.acts:
            if not a["cls"].startswith("BP_BerlinRuin_"):
                continue
            piece = a["cls"][len("BP_BerlinRuin_"):-2]
            dims = T.KIT.get(piece) or T.B_DIMS.get(piece)
            if dims and piece != "B8_DebrisBed":
                self.ruins.append(dict(a, piece=piece, dims=dims))
        self.sett = [ln for ln in self.lanes if "Sett" in ln["cls"]]
        self.sett_pts = [(np.asarray(ln["pts"], float), ln["width"] / 2.0) for ln in self.sett]

    def ground(self, x, y):
        fc, fr = (x - CORNER) / 100.0, (y - CORNER) / 100.0
        c, r = int(min(max(math.floor(fc), 0), 818)), int(min(max(math.floor(fr), 0), 818))
        tc, tr = fc - c, fr - r
        Z = self.Z
        return float(Z[r, c] * (1 - tr) * (1 - tc) + Z[r, c + 1] * (1 - tr) * tc + Z[r + 1, c] * tr * (1 - tc) +
                     Z[r + 1, c + 1] * tr * tc)


def seg_dist(px, py, pts):
    a, b = pts[:-1], pts[1:]
    d = b - a
    L = np.maximum((d ** 2).sum(1), 1e-6)
    t = np.clip(((px - a[:, 0]) * d[:, 0] + (py - a[:, 1]) * d[:, 1]) / L, 0.0, 1.0)
    return float(np.sqrt((px - a[:, 0] - t * d[:, 0]) ** 2 + (py - a[:, 1] - t * d[:, 1]) ** 2).min())


class Placer:
    """Validity + density for decals in world coordinates; a grid hash over every decal (old and new)."""
    CELL = 1000.0

    def __init__(self, W):
        self.W = W
        self.grid = {}
        for x, y, r in W.decals:
            self._put(x, y, r)
        self.reasons = {}
        # ruin boxes (world) for "not under a wall"
        self.boxes = []
        for a in W.ruins:
            hx, hy, ox, oy = a["dims"]
            ca, sa = math.cos(math.radians(a["yaw"])), math.sin(math.radians(a["yaw"]))
            self.boxes.append((a["x"] + ox * ca - oy * sa, a["y"] + ox * sa + oy * ca, hx, hy, ca, sa))

    def _put(self, x, y, r):
        self.grid.setdefault((int(x // self.CELL), int(y // self.CELL)), []).append((x, y, r))

    def crowded(self, x, y, r, k=0.42):
        gx, gy = int(x // self.CELL), int(y // self.CELL)
        for i in (-1, 0, 1):
            for j in (-1, 0, 1):
                for (qx, qy, qr) in self.grid.get((gx + i, gy + j), ()):
                    if math.hypot(qx - x, qy - y) < k * (r + qr):
                        return True
        return False

    def under_wall(self, x, y):
        for cx, cy, hx, hy, ca, sa in self.boxes:
            dx, dy = x - cx, y - cy
            if abs(dx) > 2000 or abs(dy) > 2000:
                continue
            lx, ly = dx * ca + dy * sa, -dx * sa + dy * ca
            if abs(lx) < hx - 40.0 and abs(ly) < hy - 40.0 and hx > 150.0:
                return True
        return False

    def why_not(self, e, wall_ok=False):
        x, y = e["x"], e["y"]
        W = self.W
        if abs(x) > LIMIT or abs(y) > LIMIT:
            return "edge"
        for ox, oy in ((0, 0), (150, 0), (-150, 0), (0, 150), (0, -150)):
            if W.ground(x + ox, y + oy) < -60.0:
                return "canal"
        r = 0.25 * (e["size"] + e.get("size2", e["size"]))
        if any(seg_dist(x, y, p) < 330.0 + 0.3 * r for p in W.rails):
            return "rail"
        (mx, my), mr = W.mine
        if math.hypot(x - mx, y - my) < mr:
            return "mine"
        for dx, dy, dr in W.discs:
            if math.hypot(x - dx, y - dy) < dr:
                return "node"
        if not wall_ok and self.under_wall(x, y):
            return "wall"
        if self.crowded(x, y, r):
            return "crowded"
        return None

    def try_pair(self, es, wall_ok=False):
        """All or nothing: es is one decal (one half) or a decal + its 180 degree twin."""
        for e in es:
            w = self.why_not(e, wall_ok)
            if w:
                self.reasons[w] = self.reasons.get(w, 0) + 1
                return False
        for e in es:
            e["z"] = round(self.W.ground(e["x"], e["y"]), 1)
            self._put(e["x"], e["y"], 0.25 * (e["size"] + e.get("size2", e["size"])))
        return True


# ------------------------------------------------------------------------------------------------------ recipes
def rub_color(rng):
    return [1.0, round(rng.uniform(0.7, 0.9), 3), 0.0 if rng.random() < 0.5 else 1.0, round(rng.uniform(0.8, 1.0), 3)]


def make(rng, mat, x, y, size, kind, yaw, sort, size2=None, depth=None):
    e = {"mat": mat, "x": round(x, 1), "y": round(y, 1), "yaw": round(yaw % 360.0, 1), "size": round(size, 1),
         "kind": kind, "sort": sort}
    if size2:
        e["size2"] = round(size2, 1)
    if depth:
        e["depth"] = depth
    if mat.startswith(RUB):
        e["color"] = rub_color(rng)
    return e


def twin(e):
    t = dict(e)
    t["x"], t["y"] = -e["x"], -e["y"]
    t["yaw"] = round((e["yaw"] + 180.0) % 360.0, 1)
    return t


def road_decals(rng, P, out):
    W = P.W
    names = {ln["label"]: ln for ln in W.sett}
    done = 0
    for ln in W.sett:
        lab = ln["label"]
        if lab.endswith("_N"):
            continue
        tw = names.get(lab + "_N")
        pts = np.asarray(ln["pts"], float)
        if tw is not None:
            q = np.asarray(tw["pts"], float)
            err = max(seg_dist(-x, -y, q) for x, y in pts[::5])
            if err > 150.0:
                print("lane %s twin off by %.0f cm: generated per half" % (lab, err))
                tw = None
        halves = [("both", pts)] if tw is not None else []
        if tw is None:
            if lab + "_N" in names:
                halves = [("one", pts), ("one", np.asarray(names[lab + "_N"]["pts"], float))]
            else:                                        # self-symmetric lane (promenade): its y < 0 part, mirrored
                halves = [("both", pts[pts[:, 1] < 0.0])]
        hw = ln["width"] / 2.0
        for mode, pp in halves:
            s = rng.uniform(0.0, 400.0)                  # arc length carried over the 2 m dump segments
            for a, b in zip(pp[:-1], pp[1:]):
                L = float(np.linalg.norm(b - a))
                if L < 1.0:
                    continue
                tv = (b - a) / L
                nv = np.array([tv[1], -tv[0]])
                while s < L:
                    side = rng.choice([-1, 1])
                    c = a + tv * s + nv * side * rng.uniform(hw * 0.65, hw + 250.0)
                    e = make(rng, rng.choice(STREET_MATS), c[0], c[1], rng.uniform(450.0, 800.0), "street",
                             rng.uniform(0, 360), 2)
                    if P.try_pair([e, twin(e)] if mode == "both" else [e]):
                        out += [e, twin(e)] if mode == "both" else [e]
                        done += 1
                    if rng.random() < 0.6:
                        c2 = a + tv * (s + 250.0) + nv * -side * rng.uniform(hw + 50.0, hw + 400.0)
                        e2 = make(rng, RUB + rng.choice(STREET_CELLS), c2[0], c2[1], 400.0 * rng.uniform(0.7, 1.05),
                                  "street", rng.uniform(0, 360), 3)
                        if P.try_pair([e2, twin(e2)] if mode == "both" else [e2]):
                            out += [e2, twin(e2)] if mode == "both" else [e2]
                    s += rng.uniform(700.0, 1200.0)
                s -= L
    return done


def near_road(W, x, y):
    for p, hw in W.sett_pts:
        if seg_dist(x, y, p) < hw + 30.0:
            return True
    return False


def ruin_decals(rng, P, out):
    W = P.W
    rs = W.ruins
    # twins
    used, groups = set(), []
    for i, a in enumerate(rs):
        if i in used:
            continue
        j_best = None
        for j, b in enumerate(rs):
            if j != i and j not in used and b["piece"] == a["piece"] and \
                    math.hypot(b["x"] + a["x"], b["y"] + a["y"]) < 80.0:
                j_best = j
                break
        if j_best is not None:
            used |= {i, j_best}
            c = a if (a["y"] < 0 or (a["y"] == 0 and a["x"] < 0)) else rs[j_best]
            groups.append((c, True))
        else:
            used.add(i)
            groups.append((a, False))
    groups.sort(key=lambda g: (round(g[0]["x"]), round(g[0]["y"])))
    nt = sum(1 for g in groups if g[1])
    print("ruins %d: %d twin pairs, %d single (owner edits)" % (len(rs), nt, len(groups) - nt))
    for a, paired in groups:
        hx, hy, ox, oy = a["dims"]
        yaw = a["yaw"]
        piece = a["piece"]
        ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        cx, cy = a["x"] + ox * ca - oy * sa, a["y"] + ox * sa + oy * ca
        cand = []
        sides = [(hx, 0.0, 0.0, hy), (-hx, 0.0, 180.0, hy)]
        if piece[0] == "E" or piece.startswith("B5"):
            sides += [(0.0, hy, 90.0, hx), (0.0, -hy, -90.0, hx)]
        for lx, ly, out_, hs in sides:
            if rng.random() < 0.25:
                continue
            out_w = yaw + out_
            along = out_w + 90.0
            av = (math.cos(math.radians(along)), math.sin(math.radians(along)))
            ov = (math.cos(math.radians(out_w)), math.sin(math.radians(out_w)))
            bx, by = cx + lx * ca - ly * sa, cy + lx * sa + ly * ca
            for _ in range(rng.randint(1, 2)):
                d, t = rng.uniform(40.0, 240.0), rng.uniform(-0.8, 0.8) * hs
                L = rng.uniform(380.0, 560.0)
                px, py = bx + ov[0] * d + av[0] * t, by + ov[1] * d + av[1] * t
                if near_road(W, px, py):
                    continue
                cand.append((make(rng, rng.choice(BASE_MATS), px, py, L, "ruin", along - 90.0 + rng.gauss(0, 15), 3,
                                  size2=L * rng.uniform(0.55, 0.85)), True))
        if piece[0] == "E" and "HeapFin" not in piece:
            cand.append((make(rng, RUB + "09_AshSoot", cx, cy, 2.0 * hy * 0.8, "ruin", yaw + rng.uniform(-15, 15), 2,
                              size2=2.0 * hx * 0.7, depth=60.0), True))
        cand = [([e, twin(e)] if paired else [e], ok) for e, ok in cand]
        if rng.random() < 0.6:
            # camera side pad edge: south (-x) of the piece on BOTH halves (the camera looks north), so the twin is
            # not the turned copy but the same offset from the twin piece
            off = (hx + 200.0) if piece[0] == "E" else 300.0
            dy = rng.gauss(0, 150)
            e = make(rng, rng.choice(PAD_MATS), cx - off, cy + dy, rng.uniform(900, 1200), "ruin", rng.gauss(0, 10), 2,
                     size2=rng.uniform(380, 500))
            es = [e]
            if paired:
                t = dict(e)
                t["x"], t["y"] = round(-cx - off, 1), round(-cy + dy, 1)
                es.append(t)
            cand.append((es, False))
        for es, wall_ok in cand:
            if P.try_pair(es, wall_ok=wall_ok):
                out += es


def plan():
    W = World()
    # sanity: the dump's decals sit on the exported ground
    errs = [abs(a["z"] - 20.0 - W.ground(a["x"], a["y"])) for a in W.acts if "decal" in a and
            a["label"].startswith("SPI_Decal_r8_")][:200]
    print("ground check vs r8 decals: median %.1f cm" % (sorted(errs)[len(errs) // 2] if errs else -1))
    P = Placer(W)
    out = []
    rng = random.Random(9091)
    ruin_decals(rng, P, out)
    n_ruin = len(out)
    road_decals(rng, P, out)
    print("decals: ruin %d, street %d, total %d; dropped %s" % (n_ruin, len(out) - n_ruin, len(out), P.reasons))
    json.dump({"decals": out}, open(R9 + "plan.json", "w"))
    plot(W, out)
    return out


def plot(W, out):
    from PIL import Image, ImageDraw
    S = 0.02                                           # px per cm: 60000 cm -> 1200 px
    img = Image.new("RGB", (1200, 1200), (40, 40, 40))
    dr = ImageDraw.Draw(img)

    def px(x, y):                                      # north (x) up, east (y) right
        return (y + 30000.0) * S, (30000.0 - x) * S
    Zs = W.Z[::2, ::2]
    for j in range(0, 820, 4):
        for i in range(0, 820, 4):
            x, y = CORNER + i * 100.0, CORNER + j * 100.0
            if abs(x) < 30000 and abs(y) < 30000 and W.Z[j, i] < -60:
                X, Y = px(x, y)
                dr.rectangle([X - 4, Y - 4, X + 4, Y + 4], fill=(30, 60, 90))
    for ln in W.lanes:
        p = [px(x, y) for x, y in ln["pts"]]
        dr.line(p, fill=(120, 120, 120) if "Sett" in ln["cls"] else (110, 90, 60), width=max(1, int(ln["width"] * S)))
    for a in W.ruins:
        X, Y = px(a["x"], a["y"])
        dr.rectangle([X - 3, Y - 3, X + 3, Y + 3], outline=(200, 200, 200))
    for x, y, r in W.decals:
        X, Y = px(x, y)
        dr.ellipse([X - r * S, Y - r * S, X + r * S, Y + r * S], outline=(90, 70, 50))
    for e in out:
        X, Y = px(e["x"], e["y"])
        r = 0.25 * (e["size"] + e.get("size2", e["size"])) * S
        dr.ellipse([X - r, Y - r, X + r, Y + r], outline=(240, 120, 40) if e["kind"] == "street" else (230, 60, 60))
    del Zs
    img.save(R9 + "plan_r9.png")


if __name__ == "__main__":
    plan()

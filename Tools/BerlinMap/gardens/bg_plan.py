"""Ger_Berlin gardens + ruin footprint decals (owner 2026-12-10), offline planner.

    python bg_plan.py cands      -> cands.json (candidate yards + height sample points for the editor)
    python bg_plan.py plan       -> plan.json  (needs heights.json from bg_live.sample_heights)

Gardens (as SK_Spreeinsel r6 / r7): a walled or fenced yard behind or beside a host ruin, where a small ruin stood.
The small ruin, its rubble skirt, its heaps and the rubble inside the yard are removed (removed list in the plan).
Footprint decals: the M_RTS_FootprintDecal set (Field_DesertFelsentor pass 8 / Field_BerlinKanal r7 recipe).
"""
import json
import math
import random
import sys

import numpy as np
from shapely.geometry import LineString, Point, Polygon, box
from shapely.ops import unary_union
from shapely.strtree import STRtree

import bg_world as B

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
GARDEN = ENV + "Berlin/GardenWalls/BP_BerlinGarden_"
FENCE = ENV + "CrushableInstancedActor/FarmCrops/BP_DestSpline_FarmFence"
TREE = ENV + "DestructableEnvActor/BP_Scorch_Dest_DeadTree"
WILLOW = ENV + "DestructableEnvActor/BP_Scorch_Dest_DeadWillow"
BENCH = "/Game/Windmills/Meshes/SM_GardenBench"
DIRT = ["/Game/RTS_Survival/Materials/Decals/DirtTracks/MI_Decal_Dirt_0%d" % k for k in (1, 2, 3, 4)]
RUN = 400.0
FENCE_STEP = 255.0
FEET = json.load(open(B.HERE + "probe1.json"))["feet"]

HOSTS = ("E7_HalfHouse", "E5_Shell1St", "E4_StubRing", "B5_CornerL")
SMALL = ("B6_Stub", "B1_Facade1St", "B7_WallCore", "B8_DebrisBed", "E7_HalfHouse", "E6_HeapFin")
# never an obstacle and never removed
IGNORE_CLS = ("Landscape", "RecastNavMesh", "NavMeshBoundsVolume", "PostProcessVolume", "DirectionalLight", "SkyLight",
              "SkyAtmosphere", "ExponentialHeightFog", "VolumetricCloud", "Note", "RuntimeVirtualTextureVolume",
              "AmbientSound", "PointLight", "SpotLight", "RectLight", "DecalActor", "WorldSettings", "Brush",
              "DefaultPhysicsVolume", "GameplayDebuggerPlayerManager", "AbstractNavData", "WorldDataLayers",
              "LevelBounds", "NavigationData", "SphereReflectionCapture", "BoxReflectionCapture", "PlayerStart",
              "CameraActor", "LightmassImportanceVolume", "AudioVolume")
# removed when in the way of a yard
SOFT_CLS = ("BP_BerlinCoverHeap_", "BP_BerlinFurn_", "BP_Scorch_Dest_Dead", "BP_Cover_DeadTreeLog", "NiagaraActor")
RUIN_DECAL_FOLDERS = ("Berlin/Decals/Rubble", "Berlin/Decals/furndebris", "Berlin/Decals/debris", "Berlin/Detail/Decals/furn")


def is_soft(a):
    return a["cls"].startswith(SOFT_CLS)


class Plan:
    def __init__(self):
        self.W = W = B.World()
        self.by_label = {}
        for a in W.acts:
            self.by_label.setdefault(a["label"], []).append(a)
        self.ruin_poly = {r["label"]: Polygon(B.rect_pts(r["cx"], r["cy"], r["hx"], r["hy"], r["yaw"])) for r in W.ruins}
        # lanes, river, rails
        polys = []
        for p in W.lanes:
            if p["kind"] == "wall":
                continue
            grow = 500.0 if p["kind"] == "river" else 250.0
            polys.append(LineString(p["points"]).buffer(p["width"] / 2.0 + grow))
        self.lane_core = unary_union([LineString(p["points"]).buffer(p["width"] / 2.0) for p in W.lanes
                                      if p["kind"] != "wall"])
        for f in W.features:
            if f["id"].startswith("lbl_") or f["kind"] == "landmark":
                continue
            polys.append(Point(f["points"][0]).buffer(max(f.get("radius") or 0.0, 1500.0)))
        # enemy positions, mission set pieces, resources: nothing changes within 35 m of them
        for a in W.acts:
            if "x" not in a or a["cls"] == "DecalActor":
                continue
            fol = a.get("folder", "")
            if (a["cls"].startswith(("Rus_", "Enemy", "BP_Solo_", "Ger_", "Resource_", "EmbTurret", "RTS_BP_EmbTurret",
                                     "BP_SovFieldTrench", "BP_RoadSpline", "ScavObj_", "BP_Berlin_ScavCar"))
                    or fol.startswith("Mission") or "POI" in fol or fol.startswith(
                        ("Berlin/StartResources", "Berlin/ExtraRadixite", "Berlin/GroundZero", "Berlin/ForgeStation",
                         "Berlin/RailYard", "Berlin/PowerStation", "Berlin/FieldHospital", "Berlin/Tiergarten"))):
                far = 1200.0 if a["cls"].startswith(("ScavObj_", "BP_Berlin_ScavCar")) else 3500.0
                polys.append(Point(a["x"], a["y"]).buffer(far))
        self.nogo = unary_union(polys)
        # hard obstacles (actor boxes), soft things, pads, instances
        self.hard, self.hard_src, self.soft = [], [], []
        for a in W.acts:
            if "x" not in a or a["cls"] in IGNORE_CLS or a["cls"].startswith(("Landscape", "BP_BerlinRuin_")):
                continue
            if a["cls"] == "DecalActor" or "inst" in a:
                continue
            ex, ey = a["be"][0], a["be"][1]
            if max(ex, ey) > 5000.0:
                continue
            bx = box(a["bo"][0] - max(ex, 20.0), a["bo"][1] - max(ey, 20.0), a["bo"][0] + max(ex, 20.0), a["bo"][1] + max(ey, 20.0))
            if is_soft(a) or a["cls"] == "RTS_BP_NavBlocker_CharOnly_C":
                self.soft.append((a, bx))
            else:
                self.hard.append(bx)
                self.hard_src.append(a["label"])
        for r in W.ruins:
            self.hard.append(self.ruin_poly[r["label"]])
            self.hard_src.append(r["label"])
        self.pads, self.pad_src, self.rubble, self.hard_inst = [], [], [], []
        for a in W.acts:
            for comp in a.get("inst", []):
                mesh = (comp["mesh"] or "").rsplit(".", 1)[-1]
                for k, it in enumerate(comp["items"]):
                    x, y, z, yaw, sx, sy = it
                    if mesh in FEET:
                        x0, y0, x1, y1 = FEET[mesh]
                        ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
                        self.pads.append(Polygon([(x + u * sx * ca - v * sy * sa, y + u * sx * sa + v * sy * ca)
                                                  for u, v in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]))
                        self.pad_src.append((a["label"], comp["comp"], x, y))
                    elif "Rubble" in mesh or "Litter" in a.get("folder", "") or "Detail" in a.get("folder", ""):
                        self.rubble.append((a["label"], comp["comp"], x, y))
                    else:
                        self.hard.append(Point(x, y).buffer(260.0))
                        self.hard_src.append(a["label"] + "#%d" % k)
        self.hard_tree = STRtree(self.hard)
        self.pad_tree = STRtree(self.pads)
        self.rub_xy = np.array([[r[2], r[3]] for r in self.rubble]) if self.rubble else np.zeros((0, 2))
        self.decals = [a for a in W.acts if a["cls"] == "DecalActor"]
        self.dec_xy = np.array([[a["x"], a["y"]] for a in self.decals])

    # ------------------------------------------------------------------------------------------------ candidates
    def yard(self, host, side, D, W_, gap, shift):
        yaw = math.radians(host["yaw"])
        fwd, left = np.array([math.cos(yaw), math.sin(yaw)]), np.array([-math.sin(yaw), math.cos(yaw)])
        if side == "back":
            out, along, dh = -fwd, left, host["hx"]
        elif side == "left":
            out, along, dh = left, fwd, host["hy"]
        else:
            out, along, dh = -left, -fwd, host["hy"]
        base = np.array([host["cx"], host["cy"]]) + out * (dh + gap) + along * shift
        c0 = base - along * (W_ / 2.0)
        c1 = c0 + out * D
        c2 = c1 + along * W_
        c3 = base + along * (W_ / 2.0)
        return base, out, along, [c0, c1, c2, c3]

    def candidates(self):
        W = self.W
        rng = random.Random(1210)
        small = [r for r in W.ruins if r["piece"].startswith(SMALL) and r["label"].startswith("RUIN_")
                 and r["folder"] in ("Berlin/Ruins/B", "Berlin/Ruins/E") and r["s"] == [1.0, 1.0, 1.0]]
        out = []
        for host in W.ruins:
            if not host["piece"].startswith(HOSTS) or not host["label"].startswith("RUIN_"):
                continue
            if abs(host["cx"]) > 24500.0 or abs(host["cy"]) > 48500.0:
                continue
            near = [s for s in small if s["label"] != host["label"] and
                    math.hypot(s["cx"] - host["cx"], s["cy"] - host["cy"]) < 3000.0]
            if not near:
                continue
            best = None
            for side in ("back", "left", "right"):
                for D in (800.0, 1200.0):
                    for W_ in (800.0, 1200.0, 1600.0):
                        for gap in (140.0, 220.0, 300.0, 380.0, 460.0, 540.0):
                            for shift in (-400.0, -200.0, 0.0, 200.0, 400.0):
                                c = self.check(host, near, side, D, W_, gap, shift)
                                if c is None:
                                    continue
                                c["score"] += rng.uniform(0.0, 0.5)
                                if best is None or c["score"] > best["score"]:
                                    best = c
            if best:
                out.append(best)
        out.sort(key=lambda c: -c["score"])
        return out

    def check(self, host, near, side, D, W_, gap, shift):
        base, outv, along, cs = self.yard(host, side, D, W_, gap, shift)
        ring = Polygon([tuple(c) for c in cs])
        if ring.intersects(self.nogo):
            return None
        if max(abs(c[0]) for c in cs) > 25200.0 or max(abs(c[1]) for c in cs) > 49200.0:
            return None
        grown = ring.buffer(150.0)
        victims = [s for s in near if self.ruin_poly[s["label"]].intersects(grown)]
        if not victims or len(victims) > 2:
            return None
        # the yard must really take the small ruin's place
        if not any(ring.buffer(100.0).contains(Point(v["cx"], v["cy"])) for v in victims):
            return None
        vlabels = {v["label"] for v in victims}
        vbox = unary_union([self.ruin_poly[v["label"]].buffer(300.0) for v in victims])
        clear = 1e9
        wide = ring.buffer(600.0)
        for i in self.hard_tree.query(wide):
            src = self.hard_src[i]
            if src in vlabels:
                continue
            g = self.hard[i]
            d = g.distance(ring)
            if src == host["label"]:
                if d < gap - 5.0 and g.intersects(ring):
                    return None
                continue
            if d < 150.0:
                return None
            clear = min(clear, d)
        walls = LineString([tuple(c) for c in cs]).buffer(60.0)
        vpads = set()
        for i in self.pad_tree.query(walls):
            if not self.pads[i].intersects(walls):
                continue
            px_, py_ = self.pad_src[i][2], self.pad_src[i][3]
            if vbox.contains(Point(px_, py_)):
                vpads.add(i)
                continue
            return None
        for i in self.pad_tree.query(vbox):
            if vbox.contains(Point(self.pad_src[i][2], self.pad_src[i][3])):
                vpads.add(i)
        # soft things in the way
        band = LineString([tuple(c) for c in cs]).buffer(130.0)
        rm_soft = []
        for a, bx in self.soft:
            if abs(a["x"] - base[0]) > 4000.0 or abs(a["y"] - base[1]) > 4000.0:
                continue
            p = Point(a["x"], a["y"])
            if vbox.contains(p) or bx.intersects(band) or ("Heap" in a["cls"] and ring.buffer(100.0).contains(p)):
                rm_soft.append(a)
        furn = sum(1 for a in rm_soft if "Furn" in a["cls"])
        score = 10.0 - 2.5 * (len(victims) - 1) - 0.6 * len(rm_soft) - 1.5 * furn
        score += {800.0: 0.0, 1200.0: 1.0, 1600.0: 1.6}[W_] + (0.6 if D == 1200.0 else 0.0)
        score += min(clear, 900.0) / 600.0 - gap / 200.0 - abs(shift) / 400.0 + (0.8 if side == "back" else 0.0)
        # small victims that are plain wall stubs are the cheapest to lose
        score += sum(0.8 for v in victims if v["piece"].startswith(("B6", "B7", "B1")))
        return dict(host=host["label"], side=side, D=D, W=W_, gap=gap, shift=shift, score=score, clear=round(min(clear, 9999.0)),
                    victims=sorted(vlabels), ring=[[round(float(c[0]), 1), round(float(c[1]), 1)] for c in cs],
                    base=[float(base[0]), float(base[1])], out=[float(outv[0]), float(outv[1])],
                    along=[float(along[0]), float(along[1])], vpads=sorted(int(i) for i in vpads),
                    rm_soft=[a["label"] for a in rm_soft])

    # ------------------------------------------------------------------------------------------------ building
    def build_garden(self, k, c, rng, relief):
        gid = "G%02d" % k
        base, outv, along = np.array(c["base"]), np.array(c["out"]), np.array(c["along"])
        D, W_ = c["D"], c["W"]
        cs = [np.array(p) for p in c["ring"]]
        kind = "fence" if k % 2 == 1 else "wall"
        height = "Low" if rng.random() < 0.6 else "Med"
        g = dict(id=gid, host=c["host"], victims=c["victims"], kind=kind, ring=c["ring"], pieces=[], fences=[], props=[],
                 decals=[], relief=relief)
        m, nb = int(round(D / RUN)), int(round(W_ / RUN))

        def piece(name, p, yaw):
            shade, warm = rng.uniform(0.6, 0.78), rng.uniform(0.0, 0.05)
            g["pieces"].append(dict(bp=GARDEN + name, x=round(float(p[0]), 1), y=round(float(p[1]), 1), yaw=round(yaw % 360.0, 2),
                                    cpd=[round(shade + warm, 3), round(shade, 3), round(shade - warm, 3),
                                         round(rng.uniform(0.8, 1.3), 3)]))

        def run(p0, p1, h, gaps=(), pier_start=False):
            L = float(np.linalg.norm(p1 - p0))
            t = (p1 - p0) / L
            yaw = math.degrees(math.atan2(t[1], t[0]))
            n = int(round(L / RUN))
            if pier_start:
                piece("Pier_" + h, p0, yaw)
            i = 0
            while i < n:
                if i in gaps:
                    if i + 1 < n and (i + 1) not in gaps:
                        piece("Pier_" + h, p0 + t * RUN * (i + 1), yaw)
                    i += 1
                    continue
                if i + 1 < n and (i + 1) not in gaps and rng.random() < 0.6:
                    piece(h + "Long_A", p0 + t * RUN * (i + 1), yaw)
                    i += 2
                else:
                    piece("%s_%s" % (h, "B" if rng.random() < 0.3 else "A"), p0 + t * RUN * (i + 0.5), yaw)
                    i += 1

        def fence(pts, gaps=()):
            dense = [np.asarray(pts[0], float)]
            for a, b in zip(pts[:-1], pts[1:]):
                a, b = np.asarray(a, float), np.asarray(b, float)
                n = max(1, int(round(float(np.linalg.norm(b - a)) / FENCE_STEP)))
                dense += [a + (b - a) * (i / n) for i in range(1, n + 1)]
            runs, cur = [], [dense[0]]
            for i in range(1, len(dense)):
                if (i - 1) in gaps:
                    if len(cur) >= 2:
                        runs.append(cur)
                    cur = [dense[i]]
                    continue
                cur.append(dense[i])
            if len(cur) >= 2:
                runs.append(cur)
            for r in runs:
                g["fences"].append([[round(float(p[0]), 1), round(float(p[1]), 1)] for p in r])
            return dense

        gate = rng.randrange(nb)
        if kind == "wall":
            side_gap = lambda: {rng.randrange(m)} if (m > 1 and rng.random() < 0.2) else set()
            run(cs[0], cs[1], height, gaps=side_gap(), pier_start=True)
            run(cs[1], cs[2], height, gaps={gate})
            run(cs[2], cs[3], height, gaps=side_gap())
            if nb >= 3:
                # a crushable wooden fence splits the yard (vegetable plot | drying yard), open at the house end
                kdiv = rng.randrange(1, nb)
                p0 = cs[1] + along * RUN * kdiv + (-outv) * 40.0
                fence([p0, p0 - outv * (D - 300.0)])
                g["div"] = kdiv
            else:
                # small yard: a wooden fence across half of the open (house) side instead
                fence([cs[0] - outv * 20.0, cs[0] - outv * 20.0 + along * (W_ / 2.0 - 60.0)])
        else:
            # a wall along the back with a gate, crushable wooden fences down both sides, stone piers at the open ends
            run(cs[1], cs[2], height, gaps={gate} if nb >= 3 else set(), pier_start=True)
            piece("Pier_" + height, cs[2], math.degrees(math.atan2(along[1], along[0])))
            n_side = max(1, int(round((D - 60.0) / FENCE_STEP)))
            for a_, b_ in ((cs[0], cs[1] - outv * 60.0), (cs[3], cs[2] - outv * 60.0)):
                gaps = {rng.randrange(1, n_side)} if (n_side > 2 and rng.random() < 0.4) else set()
                fence([a_, b_], gaps=gaps)
            yaw_side = math.degrees(math.atan2(outv[1], outv[0]))
            piece("Pier_Low", cs[0] - outv * 30.0, yaw_side)
            piece("Pier_Low", cs[3] - outv * 30.0, yaw_side)
        gyaw = math.degrees(math.atan2(outv[1], outv[0]))
        mid = base + outv * (D / 2.0)
        if rng.random() < 0.9:
            q = mid + outv * rng.uniform(-0.2, 0.2) * D + along * rng.uniform(-0.28, 0.28) * W_
            g["props"].append(dict(kind="tree", bp=WILLOW if rng.random() < 0.25 else TREE, x=round(float(q[0]), 1),
                                   y=round(float(q[1]), 1), yaw=round(rng.uniform(0, 360), 1), s=round(rng.uniform(0.58, 0.82), 2), dz=-10.0))
        if rng.random() < 0.5:
            q = mid + outv * (D / 2.0 - 120.0) + along * rng.uniform(-0.3, 0.3) * W_
            g["props"].append(dict(kind="bench", mesh=BENCH, x=round(float(q[0]), 1), y=round(float(q[1]), 1),
                                   yaw=round(gyaw + 90.0 + rng.uniform(-20, 20), 1), s=1.0, pitch=rng.choice([0.0, 0.0, 75.0])))
        g["decals"].append(dict(mat=rng.choice(DIRT), x=round(float(mid[0]), 1), y=round(float(mid[1]), 1),
                                half=round(min(D, W_) * 0.85 / 2.0, 1), yaw=round(rng.uniform(0, 360), 1), sort=1))
        # ---- removals
        ring = Polygon([tuple(p) for p in cs])
        vbox = unary_union([self.ruin_poly[v].buffer(300.0) for v in c["victims"]])
        lines = [LineString([tuple(p) for p in cs])] + [LineString(f) for f in g["fences"]]
        band = unary_union(lines).buffer(130.0)
        rm = list(c["victims"])
        for a, bx in self.soft:
            if abs(a["x"] - base[0]) > 4000.0 or abs(a["y"] - base[1]) > 4000.0:
                continue
            p = Point(a["x"], a["y"])
            if a["cls"] == "RTS_BP_NavBlocker_CharOnly_C":
                continue
            if a["cls"] == "NiagaraActor":                       # smoulder plumes: big bounds, judge by the emitter
                if vbox.contains(p) or band.contains(p):
                    rm.append(a["label"])
                continue
            if vbox.contains(p) or bx.intersects(band) or ("Heap" in a["cls"] and ring.buffer(100.0).contains(p)):
                rm.append(a["label"])
        # a tree's infantry blocker goes with its tree
        gone = [self.by_label[l][0] for l in rm]
        for a, bx in self.soft:
            if a["cls"] == "RTS_BP_NavBlocker_CharOnly_C" and any(
                    math.hypot(a["x"] - o["x"], a["y"] - o["y"]) < 60.0 for o in gone if "Dead" in o["cls"]):
                rm.append(a["label"])
        zone = unary_union([ring.buffer(60.0), vbox])
        idx = np.nonzero((np.abs(self.dec_xy[:, 0] - base[0]) < 4000.0) & (np.abs(self.dec_xy[:, 1] - base[1]) < 4000.0))[0]
        for i in idx:
            a = self.decals[i]
            if a["folder"].startswith(RUIN_DECAL_FOLDERS) or a["label"].startswith("RUBDECAL_"):
                if zone.contains(Point(a["x"], a["y"])):
                    rm.append(a["label"])
        for l in rm:
            if len(self.by_label[l]) != 1:
                raise RuntimeError("label not unique: " + l)
        g["remove_actors"] = rm
        inst = [dict(label=self.pad_src[i][0], comp=self.pad_src[i][1], x=self.pad_src[i][2], y=self.pad_src[i][3], kind="pad")
                for i in c["vpads"]]
        if len(self.rub_xy):
            idx = np.nonzero((np.abs(self.rub_xy[:, 0] - base[0]) < 4000.0) & (np.abs(self.rub_xy[:, 1] - base[1]) < 4000.0))[0]
            rz = unary_union([vbox, band])
            for i in idx:
                if rz.contains(Point(self.rubble[i][2], self.rubble[i][3])):
                    r = self.rubble[i]
                    inst.append(dict(label=r[0], comp=r[1], x=r[2], y=r[3], kind="rubble"))
        g["remove_instances"] = inst
        g["removed_boxes"] = [[list(p) for p in self.ruin_poly[v].exterior.coords[:4]] for v in c["victims"]]
        return g


def samples(c, n=5):
    base, outv, along = np.array(c["base"]), np.array(c["out"]), np.array(c["along"])
    pts = []
    for i in range(n):
        for j in range(n):
            q = base + outv * c["D"] * (i / (n - 1.0)) + along * c["W"] * (j / (n - 1.0) - 0.5)
            pts.append([round(float(q[0]), 1), round(float(q[1]), 1)])
    return pts


def main():
    mode = sys.argv[1]
    P = Plan()
    cands = P.candidates()
    print("candidates", len(cands))
    if mode == "cands":
        for c in cands:
            c["samples"] = samples(c)
        json.dump(cands, open(B.HERE + "cands.json", "w"))
        for c in cands[:40]:
            print(c["host"], c["side"], c["D"], c["W"], c["gap"], round(c["score"], 2), c["clear"], c["victims"], len(c["rm_soft"]))
        return
    H = json.load(open(B.HERE + "heights.json"))          # {host: [z...]} in candidate sample order
    want = int(sys.argv[2]) if len(sys.argv) > 2 else 11
    only = sys.argv[3].split(",") if len(sys.argv) > 3 else None
    chosen, used_v = [], set()
    try:
        fixed = json.load(open(B.HERE + "fixed.json"))       # gardens already built in the editor keep their yard
    except Exception:
        fixed = []
    for c in fixed:
        zs = [z for z in H.get(c["host"], [0.0]) if z is not None]
        chosen.append((c, max(zs) - min(zs)))
        used_v |= set(c["victims"]) | {c["host"]}
    for c in cands:
        zs = [z for z in H.get(c["host"], []) if z is not None]
        if len(zs) < 25:
            continue
        relief = max(zs) - min(zs)
        if relief > 70.0:
            continue
        if only and c["host"] not in only:
            continue
        b = c["base"]
        if any(math.hypot(b[0] - o["base"][0], b[1] - o["base"][1]) < 7500.0 for o, _ in chosen):
            continue
        if used_v & set(c["victims"]) or c["host"] in used_v:
            continue
        used_v |= set(c["victims"]) | {c["host"]}
        chosen.append((c, relief))
        if len(chosen) >= want:
            break
    rng = random.Random(77)
    gardens = [P.build_garden(k, c, rng, round(rel, 1)) for k, (c, rel) in enumerate(chosen)]
    plan = dict(gardens=gardens, foot_decals=[])
    try:
        import bg_foot
        plan["foot_decals"] = bg_foot.plan(P, gardens)
    except ImportError:
        pass
    json.dump(plan, open(B.HERE + "plan.json", "w"), indent=0)
    for g in gardens:
        print(g["id"], g["kind"], g["host"], g["victims"], "relief", g["relief"], "pieces", len(g["pieces"]), "fences",
              len(g["fences"]), "rm", len(g["remove_actors"]), "inst", len(g["remove_instances"]))
    print("foot decals", len(plan["foot_decals"]))


if __name__ == "__main__":
    main()

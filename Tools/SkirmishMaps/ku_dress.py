"""SK_Kursk dressing: roads, tracks, trenches, dead tree belts, wrecks, the kolkhoz, crops, chalk, decals.

Less is more (owner): few things, large, well spaced; the open fields stay open. build(g) returns
{props, splines, decals}; positions come from gen_kursk.py. Each group draws from its own random seed. The second half of
the map is the first turned by 180 degrees, but every prop there gets its own yaw / variant so it never reads as a copy.
"""
import math
import random

from shapely.geometry import LineString, Point

import gen_kursk as K

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
DEA = ENV + "DestructableEnvActor/"
GP = ENV + "Splines/GroundPath/"
ROAD_BP = GP + "Road/BP_GroundPathSpline_Road"
TRACK_BP = GP + "BP_GroundPathSpline_TwoTrack"
FOOT_BP = GP + "BP_GroundPathSpline_Footpath"
TRENCH_BP = ENV + "Trenches/SteppeFieldTrench/BP_SteppeFieldTrenchSpline"
FENCE_BP = ENV + "CrushableInstancedActor/FarmCrops/BP_DestSpline_FarmFence"
WHEAT = ENV + "CrushableInstancedActor/FarmCrops/BP_CropField_Wheat"
WHEAT_BURNT = ENV + "CrushableInstancedActor/FarmCrops/BP_CropField_WheatBurned"
SCRUB = ENV + "CrushableInstancedActor/DryScrub/BP_CrushableScrub_"
TREE = ENV + "DestructableEnvActor/BP_Scorch_Dest_"
TREES = (("DeadTree", 4), ("DeadWillow", 1))         # broadleaf: a steppe shelter belt has no spruce
KU = ENV + "Kursk/"
DEC = GP + "Decals/MI_PathDecal_"
TRK = "/Game/RTS_Survival/Materials/Decals/DirtTracks/MI_Decal_Dirt_Tracks_"
CRATER = "/Game/RTS_Survival/Materials/Decals/CraterDirt/MI_Decal_Crater_Dirt_0"
SCORCH = "/Game/RTS_Survival/Blueprints/Resources/Crystals/RadixiteDecals/MI_RTS_Decal_Scorch_0"


class Dress:
    def __init__(self, g):
        self.g = g
        self.props, self.splines, self.decals = [], [], []
        self.n = {}
        self.roads = [LineString(r) for r in g.roads]
        self.tracks = [LineString(t) for t in g.tracks.values()]
        self.streams = [LineString(s) for s in g.streams]
        self.trenches = [LineString([(x * 100.0, y * 100.0) for x, y in t]) for t in K.trenches()]
        self.taken = [(n["x"], n["y"], 700.0) for n in g.nodes] + [(c["x"], c["y"], 1900.0) for c in g.captures]

    def clear(self, x, y, r, road=420.0, trench=500.0, stream=650.0):
        p = Point(x, y)
        if any(l.distance(p) < r + road for l in self.roads) or any(l.distance(p) < r + 200.0 for l in self.tracks):
            return False
        if any(l.distance(p) < r + trench for l in self.trenches) or any(l.distance(p) < r + stream for l in self.streams):
            return False
        if any(math.hypot(x - a, y - b) < K.BUILD_R * 100.0 + 200.0 for a, b in self.g.starts.values()):
            return False
        return all(math.hypot(x - a, y - b) > r + q for a, b, q in self.taken)

    def prop(self, group, bp, x, y, yaw, folder, r=200.0, col=(255, 210, 60), check=True, **kw):
        if check and not self.clear(x, y, r):
            self.g.issues.append("prop %s %s at (%.0f, %.0f) m stands in the way" % (group, bp.rsplit("/", 1)[1], x / 100, y / 100))
        k = self.n[group] = self.n.get(group, -1) + 1
        self.props.append(dict(label="%s_%02d" % (group, k), bp=bp, x=round(x, 1), y=round(y, 1), yaw=round(yaw % 360.0, 1), folder=folder,
                               r=r, col=col, **kw))
        self.taken.append((x, y, r))

    def lie(self, x, y, yaw, arm=220.0):
        """Pitch and roll that lay a hull flat on the slope (Unreal: +pitch nose up, +roll right side down)."""
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        z = self.g.z
        fwd = z(x + c * arm, y + s * arm) - z(x - c * arm, y - s * arm)
        right = z(x - s * arm, y + c * arm) - z(x + s * arm, y - c * arm)
        return round(math.degrees(math.atan2(fwd, 2 * arm)), 1), round(-math.degrees(math.atan2(right, 2 * arm)), 1)

    def decal(self, mat, x, y, half, yaw, half2=None, sort=0, depth=260.0):
        self.decals.append(dict(mat=mat, x=round(x, 1), y=round(y, 1), half=half, half2=half2 or half, yaw=round(yaw % 360.0, 1),
                                sort=sort, depth=depth))


def turned(p, side):
    return (p[0] * 100.0 * side, p[1] * 100.0 * side)


def heading(line, s):
    a, b = line.interpolate(max(0.0, s - 150.0)), line.interpolate(min(line.length, s + 150.0))
    return math.degrees(math.atan2(b.y - a.y, b.x - a.x))


def _off_crossing(self, x, y, far=2000.0):
    return all(math.hypot(x - c[0] * 100.0, y - c[1] * 100.0) > far for _i, _k, c, _w in self.g.crossings)


Dress.off_crossing = _off_crossing


TAILS = (("A", 0.72), ("B", 0.46), ("C", 0.22))         # MI_KU_TrackFade_<letter>: opacity of the last three stretches
TAIL_CM = 450.0


def fading(pts, roads, others):
    """(id suffix, points, material) of a track: an end that meets no road thins out in three steps instead of stopping dead."""
    line = LineString(pts)
    lo, hi, out = 0.0, line.length, []
    for start in (True, False):
        end = line.interpolate(0.0 if start else line.length)
        if min(r.distance(end) for r in roads) < 700.0 or min(o.distance(end) for o in others) < 1500.0:
            continue
        for n, (letter, _o) in enumerate(reversed(TAILS)):
            a, b = n * TAIL_CM, (n + 1) * TAIL_CM
            run = cut(line, a, b) if start else cut(line, line.length - b, line.length - a)
            out.append(("_%s%s" % ("s" if start else "e", letter), run, "/Game/RTS_Survival/Maps/Skirmish/SK_Kursk/MI_KU_TrackFade_" + letter))
        if start:
            lo = len(TAILS) * TAIL_CM
        else:
            hi = line.length - len(TAILS) * TAIL_CM
    return [("", cut(line, lo, hi), None)] + out


def cut(line, a, b):
    from shapely.ops import substring
    return list(substring(line, a, b).coords)


def ways(D):
    from ku_terrain_gen import resample
    for i, pts in enumerate(D.g.roads):
        D.splines.append(dict(id="Road_%d" % i, kind="road", bp=ROAD_BP, pts=resample(pts, 900.0), width=900.0,
                              mi="Road/MI_GroundPath_Road_WarTorn", folder="Roads"))
    for name, pts in D.g.tracks.items():
        for part, run, mi in fading(pts, D.roads, [LineString(q) for n, q in D.g.tracks.items() if n != name]):
            D.splines.append(dict(id="Track_" + name + part, kind="track", bp=TRACK_BP, pts=resample(run, 700.0 if mi is None else 200.0), width=520.0, folder="Roads", mi=mi))
    for i, pts in enumerate(K.trenches()):
        D.splines.append(dict(id="Trench_%02d" % i, kind="trench", bp=TRENCH_BP, pts=[(x * 100.0, y * 100.0) for x, y in pts], folder="Trenches"))
    rng = random.Random(5)
    # where a track meets the metalled road: ruts turning in, and mud dragged over the shoulder
    for name, pts in D.g.tracks.items():
        line = LineString(pts)
        for s, e in ((0.0, 1), (line.length, -1)):
            p = line.interpolate(s)
            d = min(r.distance(p) for r in D.roads)
            yaw = heading(line, s) + (0.0 if e == 1 else 180.0)
            if d < 700.0:
                q = line.interpolate(s + e * 560.0)
                D.decal(DEC + "RutJunction", q.x, q.y, 520.0, yaw - 90.0, sort=3)
                D.decal(DEC + "DustSpill", p.x, p.y, 640.0, yaw - 90.0 + rng.uniform(-8, 8), sort=4)
    rng_on = random.Random(17)
    for line in D.roads:                                                        # on the carriageway: scorches, scars, dragged mud; sparse
        s = rng_on.uniform(1500.0, 3000.0)
        while s < line.length - 1500.0:
            p, h = line.interpolate(s), heading(line, s)
            off = rng_on.uniform(-230.0, 230.0)
            x, y = p.x - off * math.sin(math.radians(h)), p.y + off * math.cos(math.radians(h))
            pick = rng_on.random() if D.off_crossing(x, y) else 1.0
            if pick < 0.30:
                D.decal(SCORCH + "%d" % rng_on.randint(1, 2), x, y, rng_on.uniform(260.0, 420.0), rng_on.uniform(0, 360), sort=5)
            elif pick < 0.62:
                D.decal(CRATER + "%d" % rng_on.randint(1, 6), x, y, rng_on.uniform(130.0, 210.0), rng_on.uniform(0, 360), sort=6)
            s += rng_on.uniform(2400.0, 6000.0)
    for i, line in enumerate(D.roads):                                          # shell holes and tracks along the road, uneven
        s = rng.uniform(2500.0, 5000.0)
        while s < line.length - 2500.0:
            p = line.interpolate(s)
            h = heading(line, s)
            off = rng.choice((-1, 1)) * rng.uniform(560.0, 820.0)
            x, y = p.x - off * math.sin(math.radians(h)), p.y + off * math.cos(math.radians(h))
            pick = rng.random() if D.off_crossing(x, y) else 1.0
            if pick < 0.45:
                D.decal(CRATER + "%d" % rng.randint(1, 6), x, y, rng.uniform(230.0, 380.0), rng.uniform(0, 360), sort=1)
            elif pick < 0.62:
                D.decal(SCORCH + "%d" % rng.randint(1, 2), x, y, rng.uniform(260.0, 420.0), rng.uniform(0, 360), sort=1)
            s += rng.uniform(2600.0, 6500.0)


def belts(D):
    """Shelter belts (the planted tree rows of the steppe), dead: one uneven double row with real gaps."""
    names = [n for n, w in TREES for _ in range(w)]
    for bi, (pts, side) in enumerate((b, s) for b in K.TREE_BELTS for s in (1, -1)):
        rng = random.Random(100 + bi)
        line = LineString([turned(p, side) for p in pts])
        s, gap_at = 0.0, rng.uniform(0.3, 0.7) * line.length
        while s < line.length:
            if abs(s - gap_at) > 900.0:
                p, h = line.interpolate(s), heading(line, s)
                off = rng.choice((-1, 1)) * 230.0 + rng.uniform(-90.0, 90.0)
                x, y = p.x - off * math.sin(math.radians(h)), p.y + off * math.cos(math.radians(h))
                if D.clear(x, y, 120.0):
                    D.prop("Tree", TREE + rng.choice(names), x, y, rng.uniform(0, 360), "TreeBelts", r=120.0, col=(40, 90, 40),
                           scale=round(rng.uniform(0.6, 0.95), 3))
            s += rng.uniform(800.0, 1700.0)


def wrecks(D):
    for i, (name, p, yaw, half) in enumerate((n, p, y, s) for n, p, y in K.WRECKS for s in (1, -1)):
        x, y = turned(p, half)
        kind = name if half == 1 else K.WRECK_TWIN.get(name, name)
        rng = random.Random(300 + i)
        head = yaw + (180.0 if half < 0 else 0.0) + rng.uniform(-9, 9)
        pitch, roll = D.lie(x, y, head)
        D.prop("Wreck", K.WRECK_BP[kind], x, y, head, "Wrecks", r=450.0, col=(255, 90, 60), pitch=pitch, roll=roll)
        D.decal(SCORCH + "%d" % rng.randint(1, 2), x, y, 620.0, rng.uniform(0, 360), sort=1)


def farms(D):
    for side in (1, -1):
        fx, fy = turned(K.FARM, side)
        base = K.FARM_YAW + (180.0 if side < 0 else 0.0)

        def at(u, v):
            c, s = math.cos(math.radians(base)), math.sin(math.radians(base))
            return fx + (u * c - v * s) * 100.0, fy + (u * s + v * c) * 100.0
        for name, u, v, yaw, r in K.FARM_PARTS:
            x, y = at(u, v)
            D.prop("Farm", K.farm_bp(name, side), x, y, base + yaw, "Kolkhoz", r=r * 100.0, col=(255, 160, 60))
        for group, name, u, v, yaw, r in K.FARM_EXTRA:
            x, y = at(u, v)
            D.prop(group, K.KU + name, x, y, base + yaw, "Kolkhoz", r=r * 100.0, col=(230, 230, 120), check=group == "Pump")
        for k, pts in enumerate(K.FARM_FENCES):
            D.splines.append(dict(id="FarmFence_%d%s" % (k, "s" if side > 0 else "n"), kind="fence", bp=FENCE_BP, pts=[at(u, v) for u, v in pts], folder="Kolkhoz"))


def fields(D):
    """Crop fields: closed uneven outlines, rows along the longest edge (the crop actor lays rows along its own X)."""
    grown = []
    for k, (kind, pts) in enumerate(K.CROPS):
        for side in (1, -1):
            P = [turned(p, side) for p in pts]
            cx, cy = sum(p[0] for p in P) / len(P), sum(p[1] for p in P) / len(P)
            a, b = max(zip(P, P[1:] + P[:1]), key=lambda e: math.dist(*e))
            yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
            D.splines.append(dict(id="Crop_%d%s" % (k, "s" if side > 0 else "n"), kind="field", bp={"wheat": WHEAT, "burnt": WHEAT_BURNT}[kind],
                                  pts=[(round(x, 1), round(y, 1)) for x, y in P], at=(cx, cy), yaw=yaw, folder="Fields"))
            for x, y in P:
                if not D.clear(x, y, 50.0):
                    D.g.issues.append("crop field %d corner (%.0f, %.0f) m stands in the way" % (k, x / 100, y / 100))
            grown.append((cx, cy, min(math.dist(p, (cx, cy)) for p in P)))
    D.taken += grown                                 # after the loop: strips of one field may lie side by side


def singles(D):
    """The hand-placed rest: pylons, monument, chalk, scrub. (blueprint, position m, yaw, radius m)"""
    for group, bp, p, yaw, r, folder, twin in K.SINGLES:
        for side in ((1, -1) if twin else (1,)):
            x, y = turned(p, side)
            D.prop(group, bp, x, y, yaw + (180.0 if side < 0 else 0.0), folder, r=r * 100.0, col=(240, 240, 240), check=group in ("Stele", "Belt"))
    for ci, (c, rad, n, mix) in enumerate(K.CLUMPS):
        for side in (1, -1):
            rng = random.Random(700 + ci * 2 + (side < 0))
            cx, cy = turned(c, side)
            tries = put = 0
            while put < n and tries < 200:
                tries += 1
                a, d = rng.uniform(0, math.tau), rad * 100.0 * rng.random() ** 0.7
                x, y = cx + d * math.cos(a), cy + d * math.sin(a)
                name, r = rng.choice(mix)
                bp = name if name.startswith("/Game") else SCRUB + name
                if D.clear(x, y, r * 100.0, stream=350.0):
                    D.prop("Clump", bp, x, y, rng.uniform(0, 360), "Steppe", r=r * 100.0, col=(120, 150, 80), check=False, scale=round(rng.uniform(0.85, 1.2), 3))
                    put += 1


def craters(D):
    rng = random.Random(900)
    for x, y, r, _depth in K.craters():
        D.decal(CRATER + "%d" % rng.randint(1, 6), x * 100.0, y * 100.0, r * 120.0, rng.uniform(0, 360), sort=0, depth=400.0)


def build(g):
    D = Dress(g)
    ways(D)
    farms(D)
    fields(D)
    wrecks(D)
    singles(D)
    belts(D)
    craters(D)
    print("dress: props %d %s, splines %d, decals %d" % (len(D.props), {k: v + 1 for k, v in D.n.items()}, len(D.splines), len(D.decals)))
    return {"props": D.props, "splines": D.splines, "decals": D.decals}

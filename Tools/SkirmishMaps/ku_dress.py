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
KU_MI = "/Game/RTS_Survival/Maps/Skirmish/SK_Kursk/MI_KU_"        # the map's own greyer copies (ku_map_build.grey_paths)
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

    def near_start(self, x, y, r=11800.0):
        """The AI's large plots reach 110 m from a start: no trees or carts in there."""
        return any(math.hypot(x - a, y - b) < r for a, b in self.g.starts.values())

    def patch(self, group, bp, x, y, half_x, half_y, yaw, folder, rng):
        """A small patch of scrub with an uneven outline, half_x by half_y cm. Plants keep their own size."""
        k = self.n[group] = self.n.get(group, -1) + 1
        b, pts = math.radians(yaw), []
        for i in range(7):
            a = 2.0 * math.pi * i / 7.0
            u, v = half_x * math.cos(a) * rng.uniform(0.68, 1.12), half_y * math.sin(a) * rng.uniform(0.68, 1.12)
            pts.append((round(x + u * math.cos(b) - v * math.sin(b), 1), round(y + u * math.sin(b) + v * math.cos(b), 1)))
        self.splines.append(dict(id="%s_%03d" % (group, k), kind="field", bp=bp, pts=pts, folder=folder, at=(x, y), yaw=yaw))
        self.taken.append((x, y, max(half_x, half_y)))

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


FORD_WATER = 640.0            # cm from the middle of a ford to where the wheel lines end
FORD_TAIL = 300.0


def dry_parts(pts):
    """[(line, start is a ford, end is a ford)]: a track cut where it goes through a ford, so no ruts lie on the water."""
    line = LineString(pts)
    gaps = sorted(line.project(Point(x * 100.0, y * 100.0)) for _i, kind, (x, y), _w in K.crossings() if kind == "ford" and line.distance(Point(x * 100.0, y * 100.0)) < 400.0)
    edges = [0.0] + [e for g in gaps for e in (g - FORD_WATER, g + FORD_WATER)] + [line.length]
    out = []
    for a, b in zip(edges[::2], edges[1::2]):
        if b - a > 8.0 * FORD_TAIL:
            out.append((cut(line, a, b), a > 0.0, b < line.length))
    return out


def fading(pts, roads, others, wet=(False, False)):
    """(id suffix, points, material) of a track: an end that meets no road thins out in three steps instead of stopping dead.
    wet: which ends stop at a ford (they always thin out, over a shorter way)."""
    line = LineString(pts)
    lo, hi, out = 0.0, line.length, []
    for start in (True, False):
        end = line.interpolate(0.0 if start else line.length)
        ford = wet[0 if start else 1]
        if not ford and (min(r.distance(end) for r in roads) < 700.0 or min([o.distance(end) for o in others] or [9e9]) < 1500.0):
            continue
        tail = FORD_TAIL if ford else TAIL_CM
        for n, (letter, _o) in enumerate(reversed(TAILS)):
            a, b = n * tail, (n + 1) * tail
            run = cut(line, a, b) if start else cut(line, line.length - b, line.length - a)
            out.append(("_%s%s" % ("s" if start else "e", letter), run, "/Game/RTS_Survival/Maps/Skirmish/SK_Kursk/MI_KU_TrackFade_" + letter))
        if start:
            lo = len(TAILS) * tail
        else:
            hi = line.length - len(TAILS) * tail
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
        for leg, (dry, *wet) in enumerate(dry_parts(pts)):
            for part, run, mi in fading(dry, D.roads, [LineString(q) for n, q in D.g.tracks.items() if n != name], wet):
                D.splines.append(dict(id="Track_%s%s%s" % (name, "_%d" % leg if leg else "", part), kind="track", bp=TRACK_BP,
                                      pts=resample(run, 700.0 if mi is None else 150.0), width=520.0, folder="Roads", mi=mi))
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
                D.decal(KU_MI + "RutJunction", q.x, q.y, 520.0, yaw - 90.0, sort=3)
                D.decal(KU_MI + "DustSpill", p.x, p.y, 640.0, yaw - 90.0 + rng.uniform(-8, 8), sort=4)
    rng_on = random.Random(17)
    for line in D.roads:                                                        # on the carriageway: scorches, scars, dragged mud; sparse
        s = rng_on.uniform(1500.0, 3000.0)
        while s < line.length - 1500.0:
            p, h = line.interpolate(s), heading(line, s)
            off = rng_on.uniform(-230.0, 230.0)
            x, y = p.x - off * math.sin(math.radians(h)), p.y + off * math.cos(math.radians(h))
            pick = rng_on.random() if D.off_crossing(x, y) else 1.0
            if 0.30 <= pick < 0.62:                                             # no black scorch stars on the road: they look like fresh hits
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
            if pick < 0.17:                                                     # no fresh shell holes beside it: the war is long over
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
                    D.patch("Clump", bp, x, y, rng.uniform(260.0, 480.0), rng.uniform(180.0, 320.0), rng.uniform(0, 360), "Steppe", rng)
                    put += 1


MIL = DEA + "Military/Barricades/BP_Military_Dest_"
AIRPORT = DEA + "Airport/BP_Airport_Dest_"
LOGS = DEA + "NaturalCover/Logs/BP_Cover_"
FURN = ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_"
POLE = DEA + "Civilian/Poles/BP_Civilian_Dest_CrushablePole_Electric"      # 1, 2: cross arms; the ones without a suffix are street lamps
KUP = KU + "BP_KU_"


def forts(D):
    """An abandoned gun pit, wire in front of it and a broken row of hedgehogs in front of that, all on the side the other team
    comes from; the rear stays open for the squad that takes it over. What would stand on a road, track or ford is left out."""
    for k, (name, bp, (x, y), yaw, r) in enumerate(K.forts()):
        rng = random.Random(820 + k)
        x, y = x * 100.0, y * 100.0
        D.prop("Fort", bp, x, y, yaw, "GunPits", r=r * 100.0 + 150.0, col=(255, 60, 200), check=False)

        def put(group, what, ang, dist, turn, size, scale=None):
            b = math.radians(yaw + ang)
            px, py = x + dist * 100.0 * math.cos(b), y + dist * 100.0 * math.sin(b)
            if any(l.distance(Point(px, py)) < size + 450.0 for l in D.roads + D.tracks) or any(l.distance(Point(px, py)) < size + 600.0 for l in D.streams):
                return
            D.prop(group, what, px, py, yaw + ang + turn, "GunPits", r=size, col=(255, 120, 220), check=False, scale=scale)
        gap = rng.choice((1, 2, 3))                                             # one hole in the wire: the crew's own way out
        for i, ang in enumerate((-78, -47, -16, 16, 47, 78)):
            if i != gap:
                put("Wire", MIL + "BarbedWireLong", ang + rng.uniform(-4, 4), r + 7.6 + rng.uniform(-0.6, 0.8), rng.uniform(-9, 9), 300.0)    # 5.35 m long, along its own Y
        for i, ang in enumerate((-62, -46, -31, -15, 0, 15, 31, 46, 62)):
            if rng.random() < 0.14:
                continue
            put("Hedgehog", MIL + ("LargeHedgehog" if rng.random() < 0.3 else "Hedgehog"), ang + rng.uniform(-3, 3), r + (12.4 if i % 2 else 15.2) + rng.uniform(-0.7, 0.7), rng.uniform(0, 360), 130.0)
        put("FortCrates", AIRPORT + "CrateStack0%d" % rng.randint(1, 3), rng.choice((-1, 1)) * rng.uniform(104, 116), r + 3.4, rng.uniform(-20, 20), 150.0)


def village(D):
    """ku_village.py: its rows are checked there; here they only turn into props."""
    from ku_terrain_gen import V_
    rng = random.Random(90)
    for e in V_.PROPS:
        if "BP_CrushableScrub_" in e["bp"]:                                      # its scale was the patch's size, not the plants'
            D.patch("VilWeeds", e["bp"], e["x"] * 100.0, e["y"] * 100.0, 1000.0 * e.get("scale", 1.0), 750.0 * e.get("scale", 1.0), e["yaw"], "Village", rng)
            continue
        D.prop("Vil" + e["group"], e["bp"], e["x"] * 100.0, e["y"] * 100.0, e["yaw"], "Village", r=e["r"] * 100.0, col=(255, 160, 60) if e.get("solid") else (240, 230, 130),
               check=False, **({"scale": e["scale"]} if e.get("scale") else {}))
    for k, pts in enumerate(V_.FENCES):
        D.splines.append(dict(id="VilFence_%02d" % k, kind="fence", bp=FENCE_BP, pts=[(x * 100.0, y * 100.0) for x, y in pts], folder="Village"))
    for k, pts in enumerate(V_.PATHS):
        from ku_terrain_gen import resample, curve
        if k >= 3:
            D.splines.append(dict(id="VilPath_%02d" % k, kind="track", bp=FOOT_BP, pts=resample(curve(pts), 500.0), width=260.0, mi=KU_MI + "Footpath", folder="Village"))
            continue
        for part, run, mi in fading(curve(pts), D.roads, [LineString(curve(q)) for q in V_.PATHS[:3] if q is not pts] + D.tracks):          # 0-2 are the streets
            D.splines.append(dict(id="VilPath_%02d%s" % (k, part), kind="track", bp=TRACK_BP, pts=resample(run, 500.0 if mi is None else 150.0), width=420.0, mi=mi, folder="Village"))
    for k, (kind, pts) in enumerate(V_.CROPS):
        P = [(x * 100.0, y * 100.0) for x, y in pts]
        a, b = max(zip(P, P[1:] + P[:1]), key=lambda e: math.dist(*e))
        D.splines.append(dict(id="VilCrop_%02d" % k, kind="field", bp={"wheat": WHEAT, "burnt": WHEAT_BURNT}[kind], pts=P, folder="Village",
                              at=(sum(p[0] for p in P) / len(P), sum(p[1] for p in P) / len(P)), yaw=math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))))


def _group(D, group, folder, x, y, parts, rng, spread=1.0, **kw):
    """Loose parts round a point: [(blueprint, dx, dy m, yaw, radius m)]. The whole group moves or none of it does."""
    for bp, dx, dy, yaw, r in parts:
        if not D.clear(x + dx * 100.0, y + dy * 100.0, r * 100.0):
            return False
    for bp, dx, dy, yaw, r in parts:
        D.prop(group, bp, x + dx * 100.0, y + dy * 100.0, yaw + rng.uniform(-8, 8), folder, r=r * 100.0, col=(120, 220, 255), check=False, **kw)
    return True


def poles(D):
    """The telegraph line beside the metalled road: leaning, many gone, any tank breaks one off."""
    from ku_terrain_gen import V_
    line = D.roads[0]
    rng, s, k = random.Random(61), 1200.0, 0
    while s < line.length - 1200.0:
        p, h = line.interpolate(s), heading(line, s)
        out = 760.0
        if any(LineString([(fx * 100.0, fy * 100.0) for fx, fy in f]).distance(Point(p.x - out * math.sin(math.radians(h)), p.y + out * math.cos(math.radians(h)))) < 200.0 for f in V_.FENCES):
            out = 580.0                                                         # not in somebody's fence: on the road's side of it
        x, y = p.x - out * math.sin(math.radians(h)), p.y + out * math.cos(math.radians(h))
        inside = max(abs(x), abs(y)) < K.HALF * 100.0 - 300.0
        if inside and rng.random() > 0.24 and D.off_crossing(x, y, 1500.0) and D.clear(x, y, 60.0, road=300.0):
            D.prop("Pole", POLE + ("1" if k % 3 else "2"), x, y, h + 90.0 + rng.uniform(-6, 6), "Road", r=60.0, col=(120, 220, 255), check=False, wood=True,
                   pitch=round(rng.uniform(-7, 7), 1), roll=round(rng.uniform(-7, 7), 1))
        k += 1
        s += rng.uniform(2700.0, 3300.0)


def convoy(D):
    """What people left at the roadside when they fled: carts, crates, a car, spaced far apart and in small knots."""
    line, rng = D.roads[0], random.Random(62)
    kinds = [[(KUP + "Telega", 0, 0, 0, 1.9), (FURN + "24_TrunkAndSuitcases", 2.6, 1.4, 40, 0.8)],
             [(ENV + "Props/OldCars/Cover/BP_Cover_OldCar_Pickup", 0, 0, 0, 2.4), (FURN + "30_BarrelAndCrates", 3.6, -0.8, 100, 1.0)],
             [(KUP + "Telega", 0, 0, 0, 1.9), (KUP + "Telega", 5.4, 0.9, 24, 1.9)],
             [(AIRPORT + "CrateStack02", 0, 0, 0, 1.5), (FURN + "32_HandCart", 2.8, 0.6, 70, 1.1)]]
    s, k = 6000.0, 0
    while s < line.length - 6000.0:
        p, h = line.interpolate(s), heading(line, s)
        side = 1 if rng.random() < 0.5 else -1
        off = side * rng.uniform(760.0, 1050.0)
        x, y = p.x - off * math.sin(math.radians(h)), p.y + off * math.cos(math.radians(h))
        parts, c, q = kinds[k % len(kinds)], math.cos(math.radians(h)), math.sin(math.radians(h))
        if D.off_crossing(x, y, 1800.0) and not D.near_start(x, y) and _group(D, "Convoy", "Road", x, y, [(b, dx * c - dy * q, dx * q + dy * c, h + yw, r) for b, dx, dy, yw, r in parts], rng):
            k += 1
            s += rng.uniform(5200.0, 8800.0)
        else:
            s += 700.0


def ricks(D):
    """Hay ricks in broken rows on the stubble: they were never fetched."""
    for fi, pts in enumerate(K.STUBBLE):
        for side in (1, -1):
            from shapely.geometry import Polygon
            rng = random.Random(640 + fi * 2 + (side < 0))
            poly = Polygon([turned(p, side) for p in pts]).buffer(-700.0)
            if poly.is_empty:
                continue
            (x0, y0), (x1, y1) = max(zip(list(poly.minimum_rotated_rectangle.exterior.coords), list(poly.minimum_rotated_rectangle.exterior.coords)[1:]), key=lambda e: math.dist(*e))
            a = math.atan2(y1 - y0, x1 - x0)
            c, n = poly.centroid, 0
            for row in (-1, 0, 1):
                for i in range(-4, 5):
                    if rng.random() < 0.34:
                        continue
                    u, v = i * 1500.0 + (row % 2) * 700.0 + rng.uniform(-160, 160), row * 2100.0 + rng.uniform(-160, 160)
                    x, y = c.x + u * math.cos(a) - v * math.sin(a), c.y + u * math.sin(a) + v * math.cos(a)
                    if poly.contains(Point(x, y)) and D.clear(x, y, 170.0):
                        D.prop("Rick", KUP + "HayStack", x, y, rng.uniform(0, 360), "Fields", r=170.0, col=(240, 220, 110), check=False, scale=round(rng.uniform(0.85, 1.12), 3))
                        n += 1


def against_face(g, x, y, middle, yaw):
    """(x, y, yaw) at the foot of the cut face outside (x, y) as seen from the pit's middle, along the face."""
    near = []
    for dx in range(-500, 501, 50):
        for dy in range(-500, 501, 50):
            px, py = x + dx, y + dy
            sx, sy = (g.z(px + 100, py) - g.z(px - 100, py)) / 200.0, (g.z(px, py + 100) - g.z(px, py - 100)) / 200.0
            outward = sx * (px - middle[0]) + sy * (py - middle[1])
            if outward > 0:
                near.append((math.hypot(sx, sy) - math.hypot(dx, dy) / 1500.0, px, py, sx, sy))
    s, px, py, sx, sy = max(near)
    n = math.hypot(sx, sy)
    ux, uy, foot = -sx / n, -sy / n, 0.0                                        # downhill
    while foot < 300.0 and g.z(px + ux * foot, py + uy * foot) - g.z(px + ux * (foot + 50.0), py + uy * (foot + 50.0)) > 14.0:
        foot += 25.0
    face = math.degrees(math.atan2(sy, sx)) + 90.0
    if abs((face - yaw + 180.0) % 360.0 - 180.0) > 90.0:                         # keep the side that looks into the pit
        face += 180.0
    return px + ux * foot, py + uy * foot, face % 360.0


def mine_props(D):
    """The open cuts: shoring on the bench, tubs on the floor's edge and by the ramp, stores above. Tanks go through all of it."""
    for k, ((cx, cy), la, lb, _d, heaps, g) in enumerate(K.mines()):
        rng = random.Random(660 + k)
        away = 1.0 if heaps[0][1] > 0 else -1.0                                  # the heaps' side
        rows = [("ShoringFrame", -6.0, -(lb - 3.4), 0.0, 1.9), ("ShoringFrame", 0.5, -(lb - 3.2), 4.0, 1.9), ("ShoringFrame", -la + 3.6, 3.0, 88.0, 1.9),
                ("OreTub", 10.5, -5.0, 12.0, 1.4), ("OreTub", la + 10.5, 6.6, -14.0, 1.4), ("OreTub", -2.0, lb + 3.0, 74.0, 1.4),
                ("WoodPile", la - 4.0, lb + 1.5, 20.0, 1.4)]
        for name, u, v, yaw, r in rows:
            x, y = (cx + u * g) * 100.0, (cy + v * away) * 100.0
            yaw += 0.0 if g > 0 else 180.0
            if name == "ShoringFrame":                                           # it holds a face up: stand it at the foot of the steepest cut near by
                x, y, yaw = against_face(D.g, x, y, (cx * 100.0, cy * 100.0), yaw)
            D.prop("Mine", KUP + name, x, y, yaw, "Mines", r=r * 100.0, col=(255, 200, 120), check=False)
        for name, u, v, r in (("BarrelStack", la + 3.0, -(lb - 2.0), 1.5), ("CrateStack01", la + 7.0, -(lb - 3.0), 1.5)):
            D.prop("Mine", AIRPORT + name, (cx + u * g) * 100.0, (cy + v * away) * 100.0, rng.uniform(0, 360), "Mines", r=r * 100.0, col=(255, 200, 120), check=False)


def lone_trees(D):
    """Dead broadleaf trees here and there: single, in twos or threes, never a wood; fallen ones lie beside some."""
    names = [n for n, w in TREES for _ in range(w)]
    rng, half, spots, tries = random.Random(71), K.HALF * 100.0 - 900.0, [], 0
    while len(spots) < 26 and tries < 6000:
        tries += 1
        x, y = rng.uniform(-half, half), rng.uniform(-half, 0.0)
        if min((math.dist((x, y), q) for q in spots + [(-a, -b) for a, b in spots]), default=1e9) < 3600.0:
            continue
        if D.g.at(D.g.hill, x, y) > 0.75 or math.hypot(x, y) < 11500.0 or D.near_start(x, y) or not (D.clear(x, y, 500.0) and D.clear(-x, -y, 500.0)):
            continue
        spots.append((x, y))
        n = rng.choice((1, 1, 2, 2, 3))
        for side in (1, -1):
            r2 = random.Random(len(spots) * 2 + (side < 0))
            for i in range(n):
                a, d = r2.uniform(0, 2 * math.pi), 0.0 if i == 0 else r2.uniform(420.0, 760.0)
                px, py = x * side + d * math.cos(a), y * side + d * math.sin(a)
                if D.clear(px, py, 110.0):
                    D.prop("Tree", TREE + r2.choice(names), px, py, r2.uniform(0, 360), "Trees", r=110.0, col=(40, 120, 40), check=False, scale=round(r2.uniform(0.62, 1.05), 3))
            if len(spots) % 3 == 0:
                a = r2.uniform(0, 2 * math.pi)
                px, py = x * side + 900.0 * math.cos(a), y * side + 900.0 * math.sin(a)
                if D.clear(px, py, 300.0):
                    D.prop("Log", LOGS + "DeadTreeLog_%02d" % r2.choice((1, 2, 3, 4, 5, 7, 8, 9, 10)), px, py, r2.uniform(0, 360), "Trees", r=300.0, col=(150, 110, 60), check=False)


def undergrowth(D):
    """More dead brush and thistle: thick where water or shelter kept it alive (banks, old craters, belts), thin elsewhere."""
    rng = random.Random(81)

    def clump(x, y, spread, n, mix):
        for _ in range(n):
            a, d = rng.uniform(0, 2 * math.pi), spread * rng.random() ** 0.7
            px, py = x + d * math.cos(a), y + d * math.sin(a)
            name, r = rng.choice(mix)
            if D.clear(px, py, r * 100.0, stream=350.0):
                D.patch("Clump", SCRUB + name, px, py, rng.uniform(170.0, 420.0), rng.uniform(130.0, 260.0), rng.uniform(0, 360), "Steppe", rng)
    for x, y, r, _d in K.craters():
        a = rng.uniform(0, 2 * math.pi)
        clump(x * 100.0 + r * 90.0 * math.cos(a), y * 100.0 + r * 90.0 * math.sin(a), r * 55.0, 2 if r < 7 else 4, K.SCRUB_DRY)
    for line in D.streams:
        s = rng.uniform(1500.0, 4000.0)
        while s < line.length:
            p, h = line.interpolate(s), heading(line, s)
            side = rng.choice((-1, 1)) * rng.uniform(1000.0, 1500.0)
            x, y = p.x - side * math.sin(math.radians(h)), p.y + side * math.cos(math.radians(h))
            if max(abs(x), abs(y)) < K.HALF * 100.0:
                clump(x, y, 500.0, rng.randint(2, 4), K.SCRUB_BANK)
            s += rng.uniform(3500.0, 7500.0)


def build(g):
    D = Dress(g)
    ways(D)
    farms(D)
    fields(D)
    wrecks(D)
    singles(D)
    forts(D)
    mine_props(D)
    belts(D)
    village(D)
    convoy(D)
    poles(D)
    ricks(D)
    lone_trees(D)
    undergrowth(D)
    import ku_vegetation as VG                                                  # always last: it reads everything above and moves none of it
    D.LineString = LineString
    VG.patches(D)
    plants = VG.foliage(D)
    print("dress: props %d %s, splines %d, decals %d" % (len(D.props), {k: v + 1 for k, v in D.n.items()}, len(D.splines), len(D.decals)))
    g.plan = (D, plants)
    return {"props": D.props, "splines": D.splines, "decals": D.decals, "foliage": plants}

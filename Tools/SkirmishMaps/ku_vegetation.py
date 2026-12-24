"""SK_Kursk plants: where the foliage and the crushable plant patches go. Runs last in ku_dress.build(), so older entries stay as they were.

Plants stand in drifts with bare steppe between them (owner: less is more), and each kind stands where it would grow: feather grass
on the open slopes, green grass and reeds by the water, wormwood, dock and thistle on broken ground, mats on chalk and in the bases.
Foliage has no collision and goes into the engine's foliage actor. Only an AI truck that unfolds clears it (StartBuildingConstruction_ClearAIFootprint);
the other buildings and the player's do not, so nothing taller than a mat stands within 110 m of a start. The crushable patches are cleared by nobody, so their edges keep 118 m away from every start.
"""
import math
import random

import numpy as np
from scipy import ndimage
from scipy.spatial import cKDTree
from shapely.geometry import LineString, Point, Polygon

import gen_kursk as K

VEG = "/Game/RTS_Survival/Blueprints/Environment/Kursk/Vegetation/BP_KU_Veg_"
# rough radius (m) a plant takes up, for spacing
SIZE = dict(FeatherGrass_Drift=1.5, Fescue_Clump=1.2, MeadowGrass_Clump=1.1, Wildflowers_Drift=1.1, HerbMat_B=0.9, StrawLitter_A=0.9, Reed_Fringe=0.6, Hogweed_A=0.5, HerbMat_A=0.8,
            Tussock_Low=0.8, FeatherGrass_A=0.6, Dock_A=0.45, Burdock_Small=0.5, Wildflowers_A=0.5, Wormwood_Young=0.5, Fescue_A=0.5, MeadowGrass_A=0.45)
KINDS = dict(FeatherGrass_Drift=("FeatherGrass_Drift", "FeatherGrass_DriftB", "FeatherGrass_DriftC"), Fescue_Clump=("Fescue_Clump", "Fescue_ClumpB"))     # several outlines of one plant
FLAT = ("HerbMat_A", "HerbMat_B", "StrawLitter_A")                              # lie on the slope; the rest stands half upright


def lines_distance(G, lines):
    pts = np.array([l.interpolate(s).coords[0] for l in lines for s in np.arange(0.0, l.length, 60.0)])
    return cKDTree(pts).query(np.stack([G.X.ravel(), G.Y.ravel()], 1))[0].reshape(G.SHAPE)


def fair(n):
    """A noise that is the same for both teams: the map is turned by 180 degrees, so this is too."""
    return (n + n[::-1, ::-1]) / math.sqrt(2.0)


def patches(D):
    """The crushable plants. Every kind looks for its own kind of place."""
    import ku_terrain_gen as G
    g, rng, half = D.g, random.Random(910), K.HALF * 100.0
    wire = [l for l in D.trenches]
    placed, count = {}, {}

    def put(name, x, y, hx, hy, yaw):
        D.patch("Veg" + name, VEG + name, x, y, hx, hy, yaw, "Plants", rng)
        placed.setdefault(name, []).append((x, y))
        count[name] = count.get(name, 0) + 1

    def look(name, n, apart, size, good, stream=650.0, tries=9000):
        """n patches of a kind, each on both halves of the map by its own draw, at least `apart` cm from their own kind."""
        for _ in range(tries):
            if count.get(name, 0) >= n:
                return
            x, y = rng.uniform(-half + 900.0, half - 900.0), rng.uniform(-half + 900.0, half - 900.0)
            if any(sum(1 for q in placed.get(name, []) if (q[k] > 0) == ((x, y)[k] > 0)) >= math.ceil(n / 2) for k in (0, 1)):
                continue
            hx = rng.uniform(*size)
            hy = hx * rng.uniform(0.5, 0.72)
            if min((math.dist((x, y), q) for q in placed.get(name, [])), default=1e9) < apart or D.near_start(x, y, 11800.0 + hx * 1.12) or not good(x, y):
                continue
            if D.clear(x, y, hx * 1.05, stream=stream) and all(c.distance(Point(x, y)) > hx * 1.15 for c in crops):
                put(name, x, y, hx, hy, rng.uniform(0, 360))
        g.issues.append("only %d of %d patches of %s found a place" % (count.get(name, 0), n, name))

    # reeds: on the waterline, along the bank, never at a ford, the bridge or the road dam
    for line in D.streams:
        s = rng.uniform(1200.0, 2600.0)
        while s < line.length - 800.0:
            p, h = line.interpolate(s), math.radians(heading(line, s))
            side = rng.choice((-1, 1))
            nx, ny = -math.sin(h) * side, math.cos(h) * side
            edge = next((d for d in range(0, 1500, 20) if g.z(p.x + nx * d, p.y + ny * d) > -48.0), None)
            s += rng.uniform(1700.0, 3500.0)
            if edge is None or edge < 100 or max(abs(p.x), abs(p.y)) > half or not D.off_crossing(p.x, p.y, 2300.0):
                continue
            x, y, hx = p.x + nx * (edge - 10), p.y + ny * (edge - 10), rng.uniform(330.0, 640.0)
            at = Point(x, y)
            if D.near_start(x, y, 11800.0 + hx * 1.12) or any(l.distance(at) < hx + 700.0 for l in D.roads) or any(l.distance(at) < hx + 300.0 for l in D.tracks + wire) or any(math.dist((x, y), t[:2]) < hx + t[2] for t in D.taken):
                continue
            put("Reeds", x, y, hx, rng.uniform(150.0, 215.0), math.degrees(h))
    # sunflowers: what was sown last on the stubble fields; the rows run with the field
    for fi, pts in enumerate(K.STUBBLE):
        for side in (1, -1):
            poly = Polygon([(x * 100.0 * side, y * 100.0 * side) for x, y in pts])
            box = list(poly.minimum_rotated_rectangle.exterior.coords)
            (x0, y0), (x1, y1) = max(zip(box, box[1:]), key=lambda e: math.dist(*e))
            a = math.degrees(math.atan2(y1 - y0, x1 - x0))
            for _ in range(900):
                x, y = rng.uniform(*poly.bounds[::2]), rng.uniform(*poly.bounds[1::2])
                hx, hy = rng.uniform(850.0, 1250.0), rng.uniform(430.0, 620.0)
                if poly.contains(Point(x, y)) and not D.near_start(x, y, 11800.0 + hx * 1.12) and D.clear(x, y, hx * 0.95):
                    put("Sunflowers", x, y, hx, hy, a + rng.uniform(-3, 3))
                    break
    at = g.at
    n1, stubble = fair(G.fbm(911, 40.0, 3)), g.W["KU_Stubble"].astype(float)
    crops = [Polygon(sp["pts"]) for sp in D.splines if sp["kind"] == "field"] + [LineString(sp["pts"]).buffer(210.0) for sp in D.splines if "TwoTrack" in sp["bp"]]
    pale = np.quantile(n1, 0.80)
    crater = [(x * 100.0, y * 100.0, r * 100.0) for x, y, r, _d in K.craters()]
    trees = [(p["x"], p["y"]) for p in D.props if p["folder"] in ("TreeBelts", "Trees")]
    village = [(p["x"], p["y"]) for p in D.props if p["folder"] in ("Village", "Kolkhoz")]
    wrecks = [(p["x"], p["y"]) for p in D.props if p["folder"] in ("Wrecks", "GunPits", "Roadblock")]
    near = lambda pts, x, y, lo, hi: lo < min(math.dist((x, y), q) for q in pts) < hi  # noqa: E731
    look("Blackthorn", 12, 4200.0, (320.0, 480.0), lambda x, y: near(trees, x, y, 300.0, 1000.0) or any(0.9 * r < math.dist((x, y), (a, b)) < r + 700.0 for a, b, r in crater))
    look("Burdock", 8, 3500.0, (280.0, 400.0), lambda x, y: near(village, x, y, 300.0, 1100.0) or 900.0 < at(g.d_stream, x, y) < 1500.0)
    look("Tumbleweed", 10, 4200.0, (480.0, 700.0), lambda x, y: near(wrecks, x, y, 500.0, 1300.0) or any(l.distance(Point(x, y)) < 1400.0 for l in wire))
    look("ThistleThicket", 12, 4200.0, (260.0, 420.0), lambda x, y: at(g.d_road, x, y) < 1900.0 or near(village, x, y, 400.0, 1800.0))
    look("Wormwood", 14, 4200.0, (260.0, 460.0), lambda x, y: at(g.d_track, x, y) < 1900.0 or at(g.d_road, x, y) < 2600.0)
    look("TallGrass", 18, 4000.0, (380.0, 760.0), lambda x, y: at(n1, x, y) > pale and at(g.hill, x, y) < 0.8 and at(stubble, x, y) < 40.0)
    print("crushable plants: %d %s" % (sum(count.values()), count))


def heading(line, s):
    a, b = line.interpolate(max(0.0, s - 150.0)), line.interpolate(min(line.length, s + 150.0))
    return math.degrees(math.atan2(b.y - a.y, b.x - a.x))


def foliage(D):
    """{plant: [[x, y, z, yaw, normal x, normal y, scale], ...]} in cm."""
    import ku_terrain_gen as G
    g, S, half = D.g, G.smoothstep, K.HALF * 100.0
    rng = np.random.RandomState(920)
    X, Y, Z = G.X, G.Y, g.Z
    # ---- where nothing may stand
    free = (np.maximum(np.abs(X), np.abs(Y)) < half + 7500.0) & (g.d_road > 470.0) & (g.d_track > 290.0) & (g.dug < 0.05)
    free &= lines_distance(G, D.trenches) > 330.0
    for sp in D.splines:                                                       # crops and patches keep their own floor; the footpaths stay walked bare
        if sp["kind"] == "field":
            x, y = sp["at"]
            r = max(math.dist((x, y), p) for p in sp["pts"])
            m = np.hypot(X - x, Y - y) < r + 100.0
            free &= ~(m & G.mask([tuple(p) for p in sp["pts"]])) if m.any() else True
    feet = [D.LineString(sp["pts"]) for sp in D.splines if sp["bp"].endswith("Footpath")]
    if feet:
        free &= lines_distance(G, feet) > 130.0
    ruts = [D.LineString(sp["pts"]) for sp in D.splines if "TwoTrack" in sp["bp"]]     # the village's own cart tracks, which g.d_track does not know
    free &= lines_distance(G, ruts) > 330.0

    def around(x, y, r):
        """Slice of the grid within r of a point, and the distances there."""
        i, j, k = int((G.SIZE / 2 - x) / 100.0), int((y + G.SIZE / 2) / 100.0), int(r / 100.0) + 2
        s = (slice(max(0, i - k), i + k + 1), slice(max(0, j - k), j + k + 1))
        return s, np.hypot(X[s] - x, Y[s] - y)
    open_ground = free.copy()                                                  # without the props: the tufts at their feet need this one
    reach = lambda p: p["r"] + 200.0 if p["folder"] == "GunPits" else min(p["r"], 700.0) + 60.0  # noqa: E731
    for p in D.props:
        s, d = around(p["x"], p["y"], reach(p))
        free[s] &= d > reach(p)
    for n in g.nodes:
        s, d = around(n["x"], n["y"], 420.0)
        free[s] &= d > 420.0
    base, ring = S(12100.0, 11200.0, g.d_start - G.fbm(930, 18.0, 3) * 700.0), np.zeros(G.SHAPE)
    for c in g.captures:
        ring = np.maximum(ring, np.hypot(X - c["x"], Y - c["y"]) < 1350.0)
    free &= (g.d_start > 2600.0) & (ring < 0.5)
    ford = np.zeros(G.SHAPE, bool)
    for _i, _k, (x, y), _w in g.crossings:
        ford |= np.hypot(X - x * 100.0, Y - y * 100.0) < 1500.0
    dry = free & (Z > -15.0)
    tall = dry & (base < 0.02) & ~ford                                         # buildings reach 110 m from a start and mostly clear nothing: only flat mats and litter in there
    # ---- what the ground is like
    W = {k: v / 255.0 for k, v in g.W.items()}
    moist = np.maximum(1.0 - S(500.0, 3000.0, g.d_stream), np.clip(g.silt + 0.5 * g.old, 0, 1))
    verge = np.maximum((1.0 - S(650.0, 1300.0, g.d_road)), (1.0 - S(420.0, 900.0, g.d_track)) * 0.7)
    homes = np.zeros(G.SHAPE)
    for p in D.props:
        if p["folder"] in ("Village", "Kolkhoz", "Mines"):
            s, d = around(p["x"], p["y"], 1500.0)
            homes[s] = np.maximum(homes[s], 1.0 - S(500.0, 1500.0, d))
    broken = np.maximum(verge, homes)
    burnt = np.zeros(G.SHAPE)
    for x, y, r in K.burns():
        burnt = np.maximum(burnt, 1.0 - S(0.6, 1.0, np.hypot(X / 100.0 - x, Y / 100.0 - y) / r))
    steppe = np.clip(W["KU_DeadSteppe"] * 1.25, 0, 1) * (1.0 - burnt)

    def drift(seed, wave, share, soft=0.06):
        """0..1: the highest `share` of a noise, so exactly that much of the map; soft edge."""
        n = fair(G.fbm(seed, wave, 3))
        lo, hi = np.quantile(n, 1.0 - share), np.quantile(n, 1.0 - share * (1.0 - soft * 8.0))
        return S(lo, hi, n)
    silver, ash, green = drift(911, 40.0, 0.18), drift(922, 34.0, 0.24), drift(923, 22.0, 0.55)
    bloom, weeds, mats, straw, shore = drift(924, 15.0, 0.16), drift(925, 18.0, 0.45), drift(926, 14.0, 0.26), drift(927, 14.0, 0.30), drift(928, 12.0, 0.60)
    halo = lambda d: np.clip(d * (1.0 - d) * 4.0, 0, 1)  # noqa: E731                    # the frayed edge of a drift
    calm = 0.15 + 0.85 * S(700.0, 1900.0, lines_distance(G, D.trenches))       # the ground round a trench stays quiet
    roomy = ndimage.binary_erosion(tall, iterations=2)                         # a big clump needs 2 m more on every side
    # ---- plants per square metre
    rho = dict(
        FeatherGrass_Drift=roomy * calm * silver * steppe * (1 - moist) * 0.034,
        FeatherGrass_A=tall * calm * steppe * (1 - moist) * (halo(silver) * 0.030 + silver * 0.015),
        Fescue_Clump=roomy * calm * ash * steppe * (1 - silver) * 0.030,
        Fescue_A=tall * calm * (ash * 0.025 + halo(ash) * 0.03) * (1 - 0.8 * silver) * (1 - 0.8 * W["KU_Stubble"]) * (1 - burnt),
        Tussock_Low=tall * (ash * 0.016 + green * moist * 0.02) * (1 - burnt),
        MeadowGrass_Clump=roomy * moist * green * 0.055,
        MeadowGrass_A=tall * (moist * green * 0.05 + homes * weeds * 0.04),
        Wildflowers_Drift=roomy * bloom * np.maximum(moist * 0.8, steppe * 0.45) * (1 - silver) * 0.034,
        Wildflowers_A=tall * bloom * np.maximum(moist, steppe * 0.5) * 0.030,
        HerbMat_B=tall * mats * (1 - burnt) * (0.35 + 0.65 * np.maximum(W["KU_Chalk"], moist)) * 0.024,
        HerbMat_A=dry * (mats * 0.014 + bloom * 0.012) * (1 - burnt),
        StrawLitter_A=dry * (base * straw * 0.010 + homes * 0.012),
        Wormwood_Young=tall * broken * weeds * 0.050,
        Dock_A=tall * np.maximum(broken, moist * 0.6) * weeds * 0.016,
        Hogweed_A=tall * np.maximum(homes, moist * 0.5) * weeds * 0.016,
        Burdock_Small=tall * np.maximum(homes, moist * 0.4) * (1 - weeds) * 0.012,
        Reed_Fringe=free * ~ford * (base < 0.02) * (Z > -52.0) * (Z < -26.0) * (g.d_stream < 1300.0) * shore * 0.24,
    )
    out_there = np.maximum(np.abs(X), np.abs(Y)) + (G.fbm(929, 45.0, 3) - 0.5) * 9000.0     # thins out unevenly past the map's edge, no straight end
    edge = 1.0 - S(half + 800.0, half + 5500.0, out_there)
    rho = {k: v * edge for k, v in rho.items()}
    gx, gy = np.gradient(ndimage.gaussian_filter(Z, 0.7), 100.0)               # X falls and Y rises along the grid
    gx = -gx
    cells, n_cells, out, total = {}, 0, {}, 0.0

    def seat(name, x, y, scale, gap=0.62):
        """Keeps plants from standing in each other; big ones are asked first."""
        nonlocal total
        r = SIZE[name] * 100.0 * scale
        ci, cj = int(x // 300.0), int(y // 300.0)
        for i in range(ci - 1, ci + 2):
            for j in range(cj - 1, cj + 2):
                for a, b, q in cells.get((i, j), ()):
                    if math.hypot(x - a, y - b) < (r + q) * gap:
                        return False
        cells.setdefault((ci, cj), []).append((x, y, r))
        i, j = int(round((G.SIZE / 2 - x) / 100.0)), int(round((y + G.SIZE / 2) / 100.0))
        sx, sy, k = gx[i, j], gy[i, j], 1.0 if name in FLAT else 0.55
        nz = 1.0 / math.sqrt(1.0 + (sx * k) ** 2 + (sy * k) ** 2)
        name = KINDS[name][rng.randint(len(KINDS[name]))] if name in KINDS else name
        out.setdefault(name, []).append([round(x, 1), round(y, 1), round(g.z(x, y) - (0.0 if name in FLAT else 2.0), 1), round(rng.uniform(0, 360), 1), round(-sx * k * nz, 3), round(-sy * k * nz, 3),
                                         round(scale, 2)])
        total += math.pi * r * r / 1e4
        return True
    # tufts at the foot of things: what the plough, the cattle and the wind leave alone
    PX = np.array([(p["x"], p["y"]) for p in D.props])
    PR = np.array([min(p["r"], 520.0) for p in D.props])
    for k, p in enumerate(D.props):
        if p["folder"] in ("Mines", "Streams", "GunPits") or g.at(g.d_start, p["x"], p["y"]) < 11000.0:
            continue
        for _ in range(rng.poisson(1.6 if p["r"] < 260.0 else 3.2)):
            a, d = rng.uniform(0, 2 * math.pi), min(p["r"], 520.0) * rng.uniform(0.75, 1.05) + 50.0
            x, y = p["x"] + d * math.cos(a), p["y"] + d * math.sin(a)
            d_all = np.hypot(PX[:, 0] - x, PX[:, 1] - y) - PR                   # at the foot of its own prop, clear of every other one
            d_all[k] = 1e9 if d > 130.0 else 0.0
            if d_all.min() > 60.0 and g.at(open_ground.astype(float), x, y) > 0.99 and g.z(x, y) > -15.0:
                seat(("Fescue_A", "Wormwood_Young", "Fescue_A", "Dock_A", "MeadowGrass_A", "Tussock_Low")[rng.randint(6)], x, y, rng.uniform(0.8, 1.15))
    feet_n = sum(map(len, out.values()))
    for name in SIZE:
        ii, jj = np.nonzero(rng.poisson(np.clip(rho[name], 0, 1)))
        order = rng.permutation(len(ii))
        for i, j in zip(ii[order], jj[order]):
            seat(name, X[i, j] + rng.uniform(-50, 50), Y[i, j] + rng.uniform(-50, 50), rng.uniform(0.95, 1.5) if 'Grass' in name or 'Fescue' in name or 'Tussock' in name else rng.uniform(0.85, 1.25))
    n = {k: len(v) for k, v in out.items()}
    print("foliage: %d plants (%d at the foot of things), they cover %.1f %% of the free ground %s" % (sum(n.values()), feet_n, 100.0 * total / dry.sum(), n))
    return out


def preview(D, plants, path):
    """The plan on the ground picture, one colour a kind."""
    import ku_terrain_gen as G
    from PIL import Image, ImageDraw
    col = dict(Feather=(236, 232, 214), Fescue=(214, 186, 120), Meadow=(96, 150, 60), Tussoc=(150, 150, 80), Wildfl=(110, 120, 230), HerbMa=(90, 170, 130), StrawL=(230, 200, 90), Wormwo=(170, 200, 180),
               Dock_A=(190, 70, 40), Hogwee=(150, 100, 60), Burdoc=(60, 120, 40), Reed_F=(40, 200, 90))
    base = Image.open(path.replace("vegetation_plan", "preview")).convert("RGB").point(lambda v: int(v * 0.62))
    s = 3
    im = base.resize((G.V * s, G.V * s))
    dr = ImageDraw.Draw(im)
    for name, rows in plants.items():
        for x, y, _z, _yaw, _nx, _ny, k in rows:
            a, b = G.vpx(x, y)
            r = max(1.0, SIZE[name[:-1] if name not in SIZE else name] * k * s)
            dr.ellipse([a * s - r, b * s - r, a * s + r, b * s + r], fill=next(v for q, v in col.items() if name.startswith(q)))
    for sp in D.splines:
        if "/Vegetation/" in sp["bp"]:
            pts = [tuple(v * s for v in G.vpx(*p)) for p in sp["pts"]]
            dr.polygon(pts, fill=(200, 40, 160), outline=(255, 255, 255))
            dr.text(pts[0], sp["bp"].rsplit("_", 1)[1], fill=(255, 255, 255))
    im.save(path)

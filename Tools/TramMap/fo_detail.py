"""Ger_FrankfurtOder round 11 (owner 2026-12-23: "add more details to that map for the shader; the ruins, place
crushables. Modify certain ruin layouts to make them look more distinct. add missing items").

Runs at the very end of fo_dress.main() on the finished dressing, with its own RNGs: everything it does not touch is
identical to the round before. Three parts:

  layouts     selected houses inside the play area lose their stock box and get a distinct layout on the SAME lot
              (gutted front, walled court, twin firewalls, corner, razed plot, strongpoint, broken row) and a few lots
              are merged for the two big kit pieces the map hardly used (E1 corner tower, E2 courtyard)
  crushables  furniture scenes, fenced yards, cars, lamps, scrub, barriers, tank wrecks
  missing     cemetery pieces, wet craters, tracks, slab decals, smoulder, crows, litter, Giftschimmer

New dress.json keys: fences, scrub, fx, foliage; new optional keys on bps (paint, wear, uscale) and decals (color, fade).
"""
import math
import random

import numpy as np
from shapely.geometry import LineString, Point, Polygon
from shapely.ops import unary_union

import fo_world as W
import fo_districts as DI

M = None            # the running fo_dress module (set by run)
FO = '/Game/RTS_Survival/Blueprints/Environment/Frankfurt/Materials/'       # map-local instances (fo_materials.py)
FOOTD = FO + 'MI_FO_Foot_%s'
FURN_DEC = '/Game/RTS_Survival/Blueprints/Environment/Berlin/Furniture/Materials/MI_BerlinFurnitureDebris_Decal'
WATER_DEC = '/Game/RTS_Survival/Blueprints/Environment/Berlin/Roads/Decals/MI_BerlinRoadCrater_%s_Water'
FILM_DEC = '/Game/RTS_Survival/Materials/ground/Landscape/Berlin/Decals/MI_Decal_Dirt_%s_BerlinFilm'
FURN_BP = '/Game/RTS_Survival/Blueprints/Environment/Berlin/Furniture/Blueprints/BP_BerlinFurn_'
DEST = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/'
SCRUB = '/Game/RTS_Survival/Blueprints/Environment/CrushableInstancedActor/DryScrub/BP_CrushableScrub_'
PLANK = 'DBK_WoodFrame_Plank_'
ATMO = '/Game/RTS_Survival/Blueprints/Environment/Berlin/Atmosphere/NS_BerlinAtmo_Smoulder_'
LITTER = '/Game/RTS_Survival/Blueprints/Environment/Berlin/Ambient/Litter/NS_BerlinStreetLitter_B'
CROWS = '/Game/RTS_Survival/Blueprints/Environment/Animated/Birds/DesertFlocks/BP_BirdFlock_Crow'
FENCE_STEP = 255.0       # SM_FarmFence_Piece is 2.55 m: one spline point per piece

# half x, half y, centre offset x, y (fo_probe.py, 2026-12-23); walls with a rubble toe use their full bounds
SIZE = {'E1_CornerTower': (928, 1078, 148, -148), 'E2_Courtyard': (1321, 930, 91, 0), 'E3_CoreRow': (739, 1500, 29, 0),
        'E4_StubRing': (475, 528, 0, 0), 'E5_Shell1St': (528, 631, 0, 0), 'E6_HeapFin': (480, 530, 0, 0),
        'E7_HalfHouse': (331, 425, 0, 0), 'B7_WallCore': (640, 800, 0, 0), 'B8_DebrisBed': (573, 450, 0, 0),
        'B5_CornerL': (422, 430, 72, 80), 'B1_Facade1St': (150, 650, -20, 0), 'B2_Facade2St': (180, 650, -20, 0),
        'B3_Facade4St': (250, 650, -30, 0), 'B4_Firewall': (237, 650, 17, 0), 'B6_Stub': (150, 650, 0, 0),
        'G1_GardenArch': (60, 200, 0, 0)}
COVER = {'01_WallRun': (128, 285), '02_CornerL': (272, 315), '03_HeapChunk': (202, 275), '04_ToppledSlab': (156, 250),
         '05_FallenChimney': (171, 343), '06_Breastwork': (154, 297), '07_Doorway': (113, 275),
         '08_FacadePanels': (135, 380), '09_CellarLip': (330, 307), '10_MasonryBlock': (137, 228)}
FURN = {'01_Wardrobe': (61, 130), '02_IronBed': (205, 100), '03_KitchenTable': (70, 110), '04_ChairFallen': (80, 102),
        '05_Armchair': (93, 86), '06_Sofa': (92, 190), '07_Bathtub': (84, 179), '08_TiledStove': (62, 92),
        '09_Piano': (59, 150), '10_ChestOfDrawers': (53, 102), '11_BookshelfFallen': (180, 90),
        '12_KitchenDresser': (57, 116), '13_Desk': (72, 142), '14_Washstand': (51, 84), '15_ClockFallen': (222, 96),
        '16_Radiator': (77, 99), '17_Toilet': (57, 40), '18_KitchenRange': (65, 94), '19_Sideboard': (53, 182),
        '20_RoundTableTipped': (115, 103), '21_Pram': (100, 56), '22_SewingTable': (44, 100), '23_Gramophone': (54, 61),
        '24_TrunkAndSuitcases': (70, 107), '25_CoatStand': (36, 88), '26_CellarShelf': (42, 105),
        '27_WashTubMangle': (52, 137), '28_Vitrine': (48, 98), '29_LampAndRug': (159, 98), '30_BarrelAndCrates': (51, 108),
        '31_DoorLeafFallen': (203, 90), '32_HandCart': (108, 71)}
HERO = ['07_Bathtub', '02_IronBed', '09_Piano']        # enlarged; a 1.9x stove stood as high as a storey
CAR_PAINT = [(0.055, 0.075, 0.09), (0.11, 0.035, 0.03), (0.06, 0.075, 0.05), (0.13, 0.12, 0.10), (0.03, 0.03, 0.035)]
REP = {}


# ------------------------------------------------------------------------------------------------ occupancy
class Solids:
    """what stands on the ground, as polygons, for the small pieces (the lot rectangles of fo_dress are too coarse)"""
    def __init__(self):
        self.cells = {}

    def add(self, poly):
        for c in M._cells(poly):
            self.cells.setdefault(c, []).append(poly)

    def hit(self, poly):
        return any(q.intersects(poly) for c in M._cells(poly) for q in self.cells.get(c, ()))


SOL = Solids()
STREETS_U = None
KEEP_U = None


def box_at(c, X, hx, hy, ox=0.0, oy=0.0):
    X = np.asarray(X, float)
    Y = np.array([-X[1], X[0]])
    return M.rect_poly(np.asarray(c, float), X, Y, ox - hx, ox + hx, oy - hy, oy + hy)


def dirv(yaw_deg):
    a = math.radians(yaw_deg)
    return np.array([math.cos(a), math.sin(a)])


def bp_poly(e):
    name = e['bp'].split('/')[-1]
    s = e.get('scale', [1, 1, 1])
    X = dirv(e['yaw'])
    c = (e['x'], e['y'])
    if 'BP_BerlinRuin_' in name:
        k = next((v for n, v in SIZE.items() if name.replace('BP_BerlinRuin_', '').startswith(n)), (300, 300, 0, 0))
        return box_at(c, X, k[0] * s[0], k[1] * s[1], k[2] * s[0], k[3] * s[1])
    if 'BP_BerlinCoverHeap_' in name:
        return Point(*c).buffer(300 * s[0])
    if 'BP_BerlinCover_' in name:
        hx, hy = COVER[name.replace('BP_BerlinCover_', '')]
        return box_at(c, X, hx, hy)
    if 'Garden' in name:
        return box_at(c, X, 200 * s[0] * (2 if 'Long' in name else 1), 35)
    if 'BarbedWire' in name or 'FenceWire' in name:
        return box_at(c, X, 660 if 'Long' in name else 510, 70)
    if 'Brewery' in name:
        return Point(*c).buffer(1900)
    if 'OldCar' in name:
        return box_at(c, X, 250, 100)
    if 'CMT_' in name:
        return box_at(c, X, 200, 200)
    return Point(*c).buffer(170)


def put(path, c, yaw, group, poly=None, **kw):
    e = M.bp(path, float(c[0]), float(c[1]), yaw, group, **kw)
    SOL.add(poly if poly is not None else bp_poly(e))
    return e


def free(poly, street=0.0, solids=True):
    """clear ground inside the play area: no street (plus margin), keep zone, trail, tram, water or standing piece"""
    if not M.INPLAY.buffer(-300.0).contains(poly) or KEEP_U.intersects(poly):
        return False
    if (STREETS_U.buffer(street) if street else STREETS_U).intersects(poly):
        return False
    return not (solids and SOL.hit(poly))


def flat(poly, lim=60.0):
    lo, hi = M.zrange(list(poly.exterior.coords))
    return hi - lo <= lim


# ------------------------------------------------------------------------------------------------ lots
def lots():
    """the houses in play: lot rectangle + the entries standing on it (found by place, so fo_dress needs no hooks)"""
    out = []
    bps = M.OUTD['bps']
    ruins = [e for e in bps if 'BP_BerlinRuin_' in e['bp'] and 'GardenArch' not in e['bp']]
    for c, X, Y, x0, x1, y0, y1, sid in M.HOUSES:
        if not M.INPLAY.contains(Point(*c)) or x1 - x0 < 400:          # not the thin frontage facades
            continue
        poly = M.rect_poly(c, X, Y, x0, x1, y0, y1)
        mine = [e for e in ruins if poly.buffer(15).contains(Point(e['x'], e['y'])) and '/frontage' not in e['group']]
        if not mine:
            continue
        kinds = [e['bp'].split('_', 2)[2] for e in mine]
        big = next((k[:2] for k in kinds if k[0] == 'E' or k[:2] == 'B7'), 'BP')
        out.append(dict(c=np.array(c), X=np.array(X), Y=np.array(Y), x0=x0, x1=x1, y0=y0, y1=y1, sid=sid, poly=poly,
                        kind=big, dist=DI.district_at(*c), group=mine[0]['group']))
    return out


def clear_lot(poly, extra=None):
    """take away the ruins, heaps, skirts, garden walls, trees and loose bricks inside poly"""
    grown = poly.buffer(20.0)
    keepers = []
    for e in M.OUTD['bps']:
        n = e['bp'].split('/')[-1]
        mine = any(k in n for k in ('BerlinRuin', 'CoverHeap', 'BerlinGarden', 'DeadTree'))
        if mine and grown.contains(Point(e['x'], e['y'])) and '/Trails' not in e['group']:
            continue
        keepers.append(e)
    M.OUTD['bps'][:] = keepers
    for key, items in M.OUTD['ism'].items():
        if '|Feet_' in key or '|Bricks|' in key:
            items[:] = [t for t in items if not grown.contains(Point(t[0], t[1]))]


def heap(c, rng, s, group, kinds=('Brick', 'Collapse_S', 'Concrete_A')):
    put(M.HEAP_BP + rng.choice(kinds), c, rng.uniform(0, 360), group, scale=(s, s, s))


def cover(name, c, yaw, group):
    put(M.COVER_BP + name, c, yaw, group)


def slab(L, rng, cell='A0_FoundationSlab', inset=0.0, grow=60.0, sort=-2):
    """footprint decal over the lot (painted for a rectangle: size = depth, half along Y, half along X)"""
    cx = (L['x0'] + L['x1']) / 2
    c = L['c'] + L['X'] * cx
    M.decal(FOOTD % cell, c[0], c[1], M.deg(L['X']), (L['x1'] - L['x0']) / 2 + grow - inset,
            (L['y1'] - L['y0']) / 2 + grow - inset, depth=160.0, group='Detail/Slabs', sort=sort)
    M.OUTD['decals'][-1].update(color=[1.0, rng.uniform(0.0, 1.0), rng.choice([0.0, 1.0]), 1.0], fade=0.002)


def ruin(piece, c, yaw_vec, rng, group, sx=1.0, sy=1.0, feet=()):
    n0 = len(M.OUTD['bps'])
    M.ruin(piece, c, math.atan2(yaw_vec[1], yaw_vec[0]), rng, sx, sy, feet, group)
    SOL.add(bp_poly(M.OUTD['bps'][n0]))


def wall_line(a, b, h, rng, group):
    """an unbroken garden-wall run (Low / Med) from a to b, 4 m pieces stretched to fit"""
    a, b = np.asarray(a, float), np.asarray(b, float)
    ln = float(np.linalg.norm(b - a))
    if ln < 150.0:
        return
    n = max(1, int(round(ln / 400.0)))
    t = (b - a) / ln
    shade = rng.uniform(0.6, 0.78)
    for k in range(n):
        q = a + t * ln * (k + 0.5) / n
        put(M.GARDEN_BP + '%s_%s' % (h, rng.choice('AAB')), q, M.deg(t), group, scale=(ln / n / 400.0, 1, 1),
            cpd=[shade, shade, shade, rng.uniform(0.8, 1.3)])


# ------------------------------------------------------------------------------------------------ furniture
def furniture_scene(c, rng, hero=True, n=None, spread=150.0, inside=None):
    """a household spilled on the ground: soot, plaster, one big debris decal, 6-10 crushable pieces, planks"""
    c = np.asarray(c, float)
    got = []
    want = n or rng.randint(6, 9)
    keys = [rng.choice(HERO)] if hero else []
    keys += rng.sample([k for k in FURN if k not in keys], want - len(keys))
    for i, key in enumerate(keys):
        s = 1.7 if (hero and i == 0) else 1.1
        hx, hy = FURN[key][0] * 0.5 * s, FURN[key][1] * 0.5 * s
        for _ in range(30):
            p = c + np.array([rng.gauss(0, spread), rng.gauss(0, spread)])
            yaw = rng.uniform(0, 360)
            poly = box_at(p, dirv(yaw), hx + 12, hy + 12)
            if (inside is None or inside.contains(poly)) and free(poly):
                got.append((key, p, yaw, s, poly))
                SOL.add(poly)
                break
    if len(got) < 4:
        return 0
    for key, p, yaw, s, poly in got:
        M.bp(FURN_BP + key, p[0], p[1], yaw, 'Detail/Furniture', scale=(s, s, s))
    M.decal(M.DEC % 9, c[0], c[1], rng.uniform(0, 360), rng.uniform(330, 400), rng.uniform(300, 360), depth=80.0,
            group='Detail/Furniture', sort=2)
    r = rng.uniform(380, 460)
    M.decal(FURN_DEC, c[0], c[1], rng.uniform(0, 360), r, r, depth=80.0, group='Detail/Furniture', sort=4)
    M.OUTD['decals'][-1].update(color=[(rng.randrange(16) + 0.5) / 16.0, 1.0, 1.0, 1.0], fade=0.004)
    for _ in range(4):
        p = c + np.array([rng.gauss(0, 200), rng.gauss(0, 200)])
        M.ism(PLANK_PATH + PLANK + rng.choice('ABCDEFG'), p[0], p[1], M.gz(*p) + 6, rng.uniform(0, 360), (0.7,) * 3,
              pitch=90.0, group='Planks')
    return len(got)


PLANK_PATH = '/Game/DBK/Models/WoodFrame/'


# ------------------------------------------------------------------------------------------------ layouts
def broadside(n):
    """a wall whose face looks north / south stands broadside to the RTS camera and hides the ground behind it"""
    return abs(float(n[0])) > 0.6


def lay_gutted(L, rng):
    """one tall street front left standing; behind it the open cellar slab with the household on it"""
    c, X, Y = L['c'], L['X'], L['Y']
    g = 'Town/r11_gutted'
    ruin('B3_Facade4St' if not broadside(X) else 'B2_Facade2St_' + rng.choice('AB'), c + X * (L['x1'] - 120), X, rng, g)
    slab(L, rng)
    slab(L, rng, 'B1_FloorPlanTrace', inset=120.0, sort=-1)
    back = c + X * (L['x0'] + 330) + Y * rng.choice([-1, 1]) * ((L['y1'] - L['y0']) / 2 - 340)
    cover('09_CellarLip', back, M.deg(X), g)
    furniture_scene(c + X * ((L['x0'] + L['x1']) / 2 + 60), rng, inside=L['poly'])


def lay_court(L, rng):
    """a walled court: two blind firewalls, a rear wing, and a garden wall with an archway to the street"""
    c, X, Y = L['c'], L['X'], L['Y']
    g = 'Town/r11_court'
    hw = (L['y1'] - L['y0']) / 2
    mid = c + X * (L['x0'] + 650 + 20)
    for s in (-1.0, 1.0):
        ruin('B1_Facade1St_' + rng.choice('AB') if broadside(Y) else 'B4_Firewall', mid + Y * s * (hw - 150), Y * s, rng, g)
    ruin('B2_Facade2St_' + rng.choice('AB'), c + X * (L['x0'] + 130), -X, rng, g, sy=min(1.0, (hw * 2 - 500) / 1300.0))
    front = c + X * (L['x1'] - 60)
    M.bp(M.RUIN_BP + 'G1_GardenArch', front[0], front[1], M.deg(Y), g, cpd=[0.7, 0.7, 0.7, 0.9])
    SOL.add(box_at(front, X, 45, 200))
    for s in (-1.0, 1.0):
        wall_line(front + Y * s * 200, front + Y * s * (hw - 60), 'Med', rng, g)
    slab(L, rng, 'A3_PavedYard')
    furniture_scene(c + X * ((L['x0'] + L['x1']) / 2 + 120), rng, n=6, spread=130.0, inside=L['poly'])


def lay_twin(L, rng):
    """both party walls stand, the house between them is gone: a gap you can walk through"""
    c, X, Y = L['c'], L['X'], L['Y']
    g = 'Town/r11_twin'
    hw = (L['y1'] - L['y0']) / 2
    mid = c + X * (L['x0'] + L['x1']) / 2
    ruin('B4_Firewall', mid - Y * (hw - 150), -Y, rng, g)
    if rng.random() < 0.75:
        ruin('B4_Firewall', mid + Y * (hw - 150), Y, rng, g)
    else:
        ruin('B2_Facade2St_A', mid + Y * (hw - 150), Y, rng, g)
    slab(L, rng, 'B2_BrokenBurntSlab')
    cover('05_FallenChimney', mid + X * rng.uniform(-200, 100), M.deg(X) + rng.uniform(-25, 25), g)
    M.decal(M.DEC % 8, mid[0], mid[1], rng.uniform(0, 360), 520, 430, group='Detail/Twin', sort=3)


def lay_corner(L, rng):
    """only the street corner stands; the rest of the lot is a low rubble floor"""
    c, X, Y = L['c'], L['X'], L['Y']
    g = 'Town/r11_corner'
    hw = (L['y1'] - L['y0']) / 2
    # B5: the L stands on the piece's +X / +Y edges, so yaw 0 or -90 keeps one wing on the street
    if rng.random() < 0.5:
        yv, at = X, c + X * (L['x1'] - 494) + Y * (hw - 510)
    else:
        yv, at = -Y, c + X * (L['x1'] - 502) - Y * (hw - 502)
    ruin('B5_CornerL', at, yv, rng, g, feet=[('CornerL', 0, 0, 0)])
    slab(L, rng)
    side = -1.0 if yv is X else 1.0
    if hw > 560:
        cover(rng.choice(['04_ToppledSlab', '03_HeapChunk']), c + X * (L['x0'] + 260) + Y * side * (hw - 330), M.deg(X), g)


def lay_razed(L, rng):
    """burnt out and cleared: the slab, the chimney that fell across it, the cellar and what was left in it"""
    c, X, Y = L['c'], L['X'], L['Y']
    g = 'Town/r11_razed'
    hw = (L['y1'] - L['y0']) / 2
    cx = (L['x0'] + L['x1']) / 2
    slab(L, rng, 'B2_BrokenBurntSlab')
    slab(L, rng, 'B1_FloorPlanTrace', inset=80.0, sort=-1)
    s = rng.choice([-1.0, 1.0])
    cover('05_FallenChimney', c + X * (L['x1'] - 260) + Y * s * (hw - 380), M.deg(Y) + rng.uniform(-30, 30), g)
    if hw > 520 and L['x1'] - L['x0'] > 900:
        cover('09_CellarLip', c + X * (L['x0'] + 350) - Y * s * (hw - 330), M.deg(X), g)
    furniture_scene(c + X * (cx - 40) + Y * s * 60, rng, inside=L['poly'].buffer(60))


def lay_strong(L, rng):
    """bridgehead: a front turned into a position - loopholed ground floor, breastworks, a cellar post"""
    c, X, Y = L['c'], L['X'], L['Y']
    g = 'Town/r11_strong'
    hw = (L['y1'] - L['y0']) / 2
    ruin('B1_Facade1St_' + rng.choice('AB'), c + X * (L['x1'] - 120), X, rng, g)
    slab(L, rng)
    cover('09_CellarLip', c + X * (L['x0'] + 350) + Y * rng.choice([-1, 1]) * (hw - 340), M.deg(X), g)
    for s in (-1.0, 1.0):
        p = c + X * (L['x1'] + 40) + Y * s * (hw - 60)
        q = box_at(p, X, 60, 145)
        if free(q):
            put(M.BARR_BP + 'ConcreteBarrier', p, M.deg(X), g, poly=q)


def lay_row(L, rng):
    """a long terrace broken in two: a high core, a gated passage, a lone front"""
    c, X, Y = L['c'], L['X'], L['Y']
    g = 'Town/r11_row'
    s = rng.choice([-1.0, 1.0])
    ruin('B7_WallCore', c + X * (L['x1'] - 645) + Y * s * 690, X, rng, g, feet=[('RowStrip', 525, 0, 0)])
    front = c + X * (L['x1'] - 60) - Y * s * 320
    M.bp(M.RUIN_BP + 'G1_GardenArch', front[0], front[1], M.deg(Y), g, cpd=[0.7, 0.7, 0.7, 0.9])
    SOL.add(box_at(front, X, 45, 200))
    ruin('B3_Facade4St', c + X * (L['x1'] - 120) - Y * s * 1050 * 0.84, X, rng, g, sy=0.98)
    slab(L, rng)
    cover('08_FacadePanels', c + X * (L['x0'] + 300) - Y * s * 850, M.deg(X), g)
    furniture_scene(c + X * (L['x0'] + 640) - Y * s * 800, rng, inside=L['poly'])


LAYOUTS = {'gutted': (lay_gutted, 1040, 1240), 'court': (lay_court, 1270, 1190), 'twin': (lay_twin, 1040, 1040),
           'corner': (lay_corner, 940, 940), 'razed': (lay_razed, 640, 840), 'strong': (lay_strong, 1000, 1240),
           'row': (lay_row, 1400, 2900)}
# per district: share of the houses that change + which layouts it gets (each quarter keeps its own signature)
PLAN = {'altstadt': (0.45, [('court', 4), ('gutted', 3), ('twin', 2), ('razed', 1.5)]),
        'markt': (0.45, [('gutted', 4), ('court', 2), ('corner', 2)]),
        'schussfeld': (0.6, [('razed', 4), ('twin', 1)]),
        'kirchviertel': (0.4, [('corner', 2), ('razed', 2), ('gutted', 1.5), ('twin', 1)]),
        'brueckenkopf': (0.5, [('strong', 5), ('gutted', 1.5), ('corner', 1.5), ('twin', 1.5), ('razed', 1.5)]),
        'depot': (0.4, [('twin', 2), ('razed', 2)]), 'speicher': (0.4, [('twin', 2), ('gutted', 1)]),
        'bahnhofsberg': (0.35, [('razed', 3), ('corner', 1)]), 'meadows': (0.5, [('razed', 1)])}


RAZED_MAX = 11           # more would thin the streets out


def big_pieces(LL, rng):
    """E1 corner towers and E2 courtyards on merged lots: at most two houses give way, the front stays on the line"""
    done = []
    want = [('E1_CornerTower', 'altstadt', (-3000, -5500)), ('E1_CornerTower', 'markt', (8000, 9500)),
            ('E2_Courtyard', 'altstadt', (9000, -8500)), ('E1_CornerTower', 'kirchviertel', (-9500, 9500)),
            ('E2_Courtyard', 'brueckenkopf', (4500, 20000))]
    feet = {'E1_CornerTower': [('CornerTenement', 150, -150, 0)], 'E2_Courtyard': [('Courtyard', 75, 0, 0)]}
    for piece, dist, near in want:
        hx, hy, ox, oy = SIZE[piece]
        best = None
        for L in LL:
            if L['dist'] != dist or L.get('used'):
                continue
            for shift in np.arange(-900.0, 901.0, 150.0):
                X, Y = L['X'], L['Y']
                c = L['c'] + X * (L['x1'] - (ox + hx)) + Y * shift
                poly = box_at(c, X, hx, hy, ox, oy)
                gone = [q for q in LL if q['poly'].intersects(poly.buffer(30))]
                if len(gone) > 2 or any(q.get('used') for q in gone) or not flat(poly, 90.0):
                    continue
                if not M.INPLAY.contains(poly) or KEEP_U.intersects(poly) or STREETS_U.buffer(120).intersects(poly):
                    continue
                lotsu = unary_union([q['poly'] for q in gone]).buffer(80)
                rest = [e for e in M.OUTD['bps'] if 'DeadTree' not in e['bp'] and 'Garden' not in e['bp'] and
                        'CoverHeap' not in e['bp'] and abs(e['x'] - c[0]) < 3500 and abs(e['y'] - c[1]) < 3500 and
                        not lotsu.contains(Point(e['x'], e['y'])) and bp_poly(e).intersects(poly)]
                if rest:
                    continue
                d = math.hypot(c[0] - near[0], c[1] - near[1]) + 1500.0 * len(gone)
                if best is None or d < best[0]:
                    best = (d, c, X, poly, gone)
        if best is None:
            done.append([piece, dist, None])
            continue
        _, c, X, poly, gone = best
        area = unary_union([poly] + [q['poly'] for q in gone])
        for q in gone:
            clear_lot(q['poly'])
            q['used'] = True
        clear_lot(poly)
        ruins_todo.append((piece, c, X, feet[piece], poly, area))
        done.append([piece, dist, [round(c[0]), round(c[1])], len(gone)])
    return done


ruins_todo = []


def layouts(LL):
    rng = random.Random(1101)
    rep = dict(big=big_pieces(LL, rng), swapped={}, by_district={})
    jobs = []
    for dist, (share, menu) in PLAN.items():
        mine = [L for L in LL if L['dist'] == dist and not L.get('used')]
        # walk the houses street by street, so changed ones are spread and never two alike side by side
        mine.sort(key=lambda L: (L['sid'], M.STREET_LINES[L['sid']].project(Point(*L['c'])) if L['sid'] in M.STREET_LINES
                                 else 0.0))
        r = random.Random('r11|' + dist)
        acc, last = r.random(), None
        for L in mine:
            acc += share
            if acc < 1.0:
                continue
            D, F = L['x1'] - L['x0'], L['y1'] - L['y0']
            opts = [(n, w) for n, w in menu if D >= LAYOUTS[n][1] and F >= LAYOUTS[n][2] and n != last and F < 2000]
            if L['sid'] == 'main' and L['poly'].distance(M.STREET_LINES['main']) < 2200:   # the spine keeps its fronts
                opts = [o for o in opts if o[0] not in ('razed', 'twin')]
            if broadside(L['Y']):
                opts = [o for o in opts if o[0] != 'twin']
            if rep['swapped'].get('razed', 0) >= RAZED_MAX:
                opts = [o for o in opts if o[0] != 'razed']
            if L['kind'] == 'E3':
                opts = [('row', 1)]
            if not opts:
                continue
            acc -= 1.0
            last = r.choices([o[0] for o in opts], [o[1] for o in opts])[0]
            L['used'] = True
            clear_lot(L['poly'])
            jobs.append((last, L, random.Random('r11|%d|%d' % (L['c'][0], L['c'][1]))))
            rep['swapped'][last] = rep['swapped'].get(last, 0) + 1
            rep['by_district'][dist] = rep['by_district'].get(dist, 0) + 1
    # everything that stays is solid now; then build
    for e in M.OUTD['bps']:
        SOL.add(bp_poly(e))
    for m in M.OUTD['meshes']:
        if m.get('collision') and m.get('ext'):
            SOL.add(box_at((m['x'], m['y']), dirv(m['yaw']), m['ext'][0], m['ext'][1]))
    for piece, c, X, ft, poly, area in ruins_todo:
        ruin(piece, c, X, rng, 'Town/r11_big', feet=ft)
    for name, L, r in jobs:
        LAYOUTS[name][0](L, r)
    rep['kept'] = sum(1 for L in LL if not L.get('used'))
    return rep


# ------------------------------------------------------------------------------------------------ crushables
def spill_scenes(LL, target=16):
    """furniture thrown out behind and beside houses that kept their layout"""
    rng = random.Random(1102)
    pool = [L for L in LL if not L.get('used') and L['dist'] in ('altstadt', 'markt', 'kirchviertel', 'brueckenkopf')]
    rng.shuffle(pool)
    done = []
    for L in pool:
        if len(done) >= target:
            break
        c = L['c'] + L['X'] * (L['x0'] - rng.uniform(300, 420)) + L['Y'] * rng.uniform(-250, 250)
        if any(math.hypot(c[0] - a, c[1] - b) < 2600 for a, b in done):
            continue
        if furniture_scene(c, rng, hero=rng.random() < 0.6):
            done.append((c[0], c[1]))
    return len(done)


def yards(LL, target=9):
    """fenced kitchen gardens behind houses: three sides of crushable farm fence, one point per 2.55 m piece"""
    rng = random.Random(1103)
    n = 0
    M.OUTD['fences'] = []
    pool = [L for L in LL if L['dist'] in ('kirchviertel', 'altstadt', 'depot', 'brueckenkopf', 'meadows')]
    pool.sort(key=lambda L: (L['dist'] != 'kirchviertel', rng.random()))
    for L in pool:
        if n >= target:
            break
        hw = max(510.0, round((L['y1'] - L['y0']) / 2 / (FENCE_STEP / 2)) * FENCE_STEP / 2)
        for deep in (4, 3):
            d = deep * FENCE_STEP
            xb = L['x0'] - 60.0
            yard = M.rect_poly(L['c'], L['X'], L['Y'], xb - d - 260, xb, -hw - 260, hw + 260)      # no fence along a wall
            if free(yard) and flat(yard, 70.0):
                break
        else:
            continue
        SOL.add(yard.exterior.buffer(25.0))
        corners = [(xb, -hw), (xb - d, -hw), (xb - d, hw), (xb, hw)]
        for (ax, ay), (bx, by) in zip(corners, corners[1:]):
            a, b = L['c'] + L['X'] * ax + L['Y'] * ay, L['c'] + L['X'] * bx + L['Y'] * by
            k = max(1, int(round(np.linalg.norm(b - a) / FENCE_STEP)))
            pts = [a + (b - a) * i / k for i in range(k + 1)]
            if ax == bx and k > 3:                       # the back run keeps a gate: one piece left out
                g = rng.randrange(1, k - 1)
                runs = [pts[:g + 1], pts[g + 1:]]
            else:
                runs = [pts]
            for r in runs:
                if len(r) > 1:
                    M.OUTD['fences'].append([[M.r1(p[0]), M.r1(p[1]), M.r1(M.gz(*p))] for p in r])
        mid = L['c'] + L['X'] * (xb - d / 2)
        M.decal(M.DEC % 15, mid[0], mid[1], rng.uniform(0, 360), 420, 380, group='Detail/Yards', sort=1)
        n += 1
    return n


def kerb_spots(kinds, step, rng, off, hx, hy, dists=None, skip=()):
    """slots along the streets, `off` cm outside the kerb, long side (hx) along the street"""
    out = []
    for sid, (pts, w, kind) in W.STREETS.items():
        if kind not in kinds or sid in skip:
            continue
        ls = LineString(pts)
        s = rng.uniform(600, step)
        while s < ls.length - 500:
            p, t = M.frame_at(ls, s)
            side = rng.choice([-1.0, 1.0])
            q = p + np.array([-t[1], t[0]]) * side * (w / 2 + off)
            yaw = M.deg(t) + (0 if side > 0 else 180)
            poly = box_at(q, dirv(yaw), hx, hy)
            if (dists is None or DI.district_at(*q) in dists) and M.INPLAY.contains(poly) and \
                    not KEEP_U.intersects(poly) and not STREETS_U.intersects(poly) and not SOL.hit(poly) and flat(poly, 70):
                out.append((q, yaw, poly, side, sid))
            s += rng.uniform(0.7, 1.3) * step
    return out


def cars():
    rng = random.Random(1104)
    spots = kerb_spots(('main', 'road'), 1500.0, rng, 125.0, 250.0, 100.0,
                       ('altstadt', 'markt', 'kirchviertel', 'brueckenkopf', 'depot', 'speicher'))
    rng.shuffle(spots)
    n = 0
    names = ['Sedan', 'Limousine', 'PanelVan', 'Compact', 'Pickup', 'Coupe']
    placed = []
    for q, yaw, poly, side, sid in spots:
        if n >= 16:
            break
        if SOL.hit(poly) or any(math.hypot(q[0] - a, q[1] - b) < 1600 for a, b in placed):
            continue
        e = put(M.CAR_BP + names[n % len(names)], q, yaw + rng.uniform(-9, 9) + rng.choice([0, 180]), 'Detail/Cars', poly=poly)
        e['paint'] = list(rng.choice(CAR_PAINT))
        e['wear'] = round(rng.uniform(0.7, 1.0), 2)
        placed.append((q[0], q[1]))
        n += 1
    return n


def lamps():
    """crushable electric poles on the side streets, as in Berlin (the lamp poles are lit: green pools in a dead town)"""
    rng = random.Random(1105)
    n = 0
    for q, yaw, poly, side, sid in kerb_spots(('road',), 2300.0, rng, 60.0, 45.0, 45.0,
                                              ('altstadt', 'markt', 'kirchviertel', 'depot', 'speicher')):
        put(DEST + 'Civilian/Poles/BP_Civilian_Dest_CrushablePole_Electric1', q, yaw - 90.0, 'Detail/Poles', poly=poly)
        n += 1
    return n


def scrub():
    """dry brush any tank drives flat: the meadows, the razed foot of the hill, behind the churchyard"""
    rng = random.Random(1106)
    M.OUTD['scrub'] = []
    for dist, k, kinds in (('meadows', 5, ('DryGrass',)), ('schussfeld', 3, ('DeadBrush', 'DryGrass')),
                           ('kirchviertel', 2, ('DryGrass',)), ('brueckenkopf', 2, ('DeadBrush',)),
                           ('speicher', 2, ('DryGrass',))):
        D = DI.POLYS[dist]
        x0, y0, x1, y1 = D.bounds
        got = 0
        for _ in range(500):
            if got >= k:
                break
            c = np.array([rng.uniform(x0, x1), rng.uniform(y0, y1)])
            rx, ry = rng.uniform(550, 950), rng.uniform(420, 700)
            a0 = rng.uniform(0, math.pi)
            pts = []
            for i in range(9):
                a = i / 9 * 2 * math.pi
                r = rng.uniform(0.75, 1.1)
                u, v = rx * r * math.cos(a), ry * r * math.sin(a)
                pts.append((c[0] + u * math.cos(a0) - v * math.sin(a0), c[1] + u * math.sin(a0) + v * math.cos(a0)))
            poly = Polygon(pts)
            if not D.contains(poly) or not free(poly.buffer(60), street=150.0) or not flat(poly, 90.0):
                continue
            SOL.add(poly)
            M.OUTD['scrub'].append(dict(bp=SCRUB + rng.choice(kinds), x=M.r1(c[0]), y=M.r1(c[1]), z=M.r1(M.gz(*c)),
                                        poly=[[M.r1(p[0]), M.r1(p[1])] for p in pts], seed=rng.randrange(1, 9999)))
            got += 1
    return len(M.OUTD['scrub'])


def one_off(path, dist, rng, hx, hy, group, near=None, spread=3000.0, yaw=None, street=0.0, lim=70.0, tries=500, **kw):
    """one piece on free ground of a district"""
    D = DI.POLYS[dist]
    x0, y0, x1, y1 = D.bounds
    for _ in range(tries):
        c = np.array([rng.uniform(x0, x1), rng.uniform(y0, y1)]) if near is None else \
            np.array(near, float) + np.array([rng.uniform(-spread, spread), rng.uniform(-spread, spread)])
        a = rng.uniform(0, 360) if yaw is None else yaw
        poly = box_at(c, dirv(a), hx, hy)
        if D.contains(poly) and free(poly.buffer(120), street=street) and flat(poly, lim):
            return put(path, c, a, group, poly=poly, **kw)
    REP.setdefault('no_site', []).append(path.split('/')[-1])
    return None


def war_wrecks():
    rng = random.Random(1107)
    n = 0
    tank = DEST + 'Military/DestTanks/BP_Env_Destroyed'
    for name, dist, near in (('T34', 'schussfeld', None), ('T34', 'brueckenkopf', (-4000, 22000)), ('PzIII', 'altstadt', None),
                             ('T34', 'speicher', (17000, 9000)), ('PzIII', 'markt', (9000, 3000))):
        e = one_off(tank + name, dist, rng, 440, 260, 'Detail/Wrecks', near=near, street=60.0)
        if e:
            n += 1
            sz = rng.uniform(520, 640)
            M.decal(M.DEC % 9, e['x'], e['y'], rng.uniform(0, 360), sz, sz * 0.8, group='Detail/Wrecks', sort=2)
            a = dirv(e['yaw'])
            for k in (1, 2):                              # the tracks it came in on
                q = np.array([e['x'], e['y']]) - a * 620.0 * k
                M.decal(FILM_DEC % ('Tracks_0%d' % rng.randint(1, 3)), q[0], q[1], e['yaw'], 360, 220,
                        group='Detail/Wrecks', sort=1)
    n += one_off(DEST + 'Civilian/BP_Civilian_Dest_Bus', 'markt', rng, 660, 190, 'Detail/Wrecks', near=(1500, 5500),
                 spread=4500.0) is not None
    for k in range(3):
        n += one_off(DEST + 'Industrial/BP_Industrial_Dest_Container', 'speicher' if k < 2 else 'depot', rng, 150, 620,
                     'Detail/Wrecks', street=100.0) is not None
    return n


def barriers():
    """concrete blocks pulled across half a lane's shoulder at the depot road and the bridge approach"""
    rng = random.Random(1108)
    n = 0
    for q, yaw, poly, side, sid in kerb_spots(('main', 'road'), 1900.0, rng, 95.0, 145.0, 60.0, ('brueckenkopf', 'depot')):
        put(M.BARR_BP + 'ConcreteBarrier', q, yaw - 90.0 + rng.uniform(-12, 12), 'Detail/Barriers', poly=poly)
        n += 1
        if n >= 10:
            break
    return n


# ------------------------------------------------------------------------------------------------ missing items
def churchyard():
    """the cemetery pieces Berlin has and this churchyard lacked"""
    rng = random.Random(1109)
    cx, cy = W.REG['marienkirche']['rect']['at']
    n = 0
    n += one_off(M.CMT_BP + '10_Chapel', 'kirchviertel', rng, 830, 470, 'Districts/Churchyard', near=(cx - 3500, cy),
                 spread=5000.0, yaw=90.0, street=300.0, tries=900) is not None
    for k in range(4):
        n += one_off(M.CMT_BP + '04_WalledPlot', 'kirchviertel', rng, 190, 200, 'Districts/Churchyard', near=(cx, cy),
                     spread=4200.0, yaw=90.0) is not None
    n += one_off(M.CMT_BP + '08_MausoleumFlat', 'kirchviertel', rng, 200, 200, 'Districts/Churchyard', near=(cx, cy),
                 spread=4500.0, yaw=90.0) is not None
    return n


def ground_marks(LL):
    """wet shell holes and tank tracks on the streets, soot at the feet of the houses that stayed, prints on trails"""
    rng = random.Random(1110)
    n = dict(water=0, tracks=0, soot=0)
    last = []
    for sid, (pts, w, kind) in W.STREETS.items():
        ls = LineString(pts)
        s = rng.uniform(800, 2600)
        while s < ls.length - 400:
            p, t = M.frame_at(ls, s)
            q = p + np.array([-t[1], t[0]]) * rng.uniform(-w / 4, w / 4)
            ok = M.INPLAY.contains(Point(*q)) and not M.on_bridge(*q, 600) and math.hypot(q[0] - 1500, q[1] + 33000) > 4500
            if ok and rng.random() < 0.4 and not M.TRAM_POLY.contains(Point(*q)):
                sz = rng.uniform(260, 420)
                kinds = ['Bricks_0%d' % k for k in range(1, 7)] + ['Dirt_0%d' % k for k in range(1, 7)] + \
                    ['Scorched_Dirt_0%d' % k for k in (1, 4, 5)]
                M.decal(WATER_DEC % rng.choice(kinds), q[0], q[1], rng.uniform(0, 360), sz, sz * rng.uniform(0.85, 1.0),
                        depth=120.0, group='Detail/WetCraters', sort=5)
                M.OUTD['decals'][-1]['fade'] = 0.003
                n['water'] += 1
            elif ok and rng.random() < 0.5:
                M.decal(FILM_DEC % ('Tracks_0%d' % rng.randint(1, 3)), q[0], q[1], M.deg(t) + rng.uniform(-6, 6), 420, 250,
                        depth=120.0, group='Detail/Tracks', sort=3)
                n['tracks'] += 1
            s += rng.uniform(1100, 2400)
    # tracks across the open quarters
    for dist, k in (('schussfeld', 10), ('brueckenkopf', 12), ('speicher', 10), ('meadows', 6)):
        D = DI.POLYS[dist]
        x0, y0, x1, y1 = D.bounds
        for _ in range(k):
            c = np.array([rng.uniform(x0, x1), rng.uniform(y0, y1)])
            a = rng.uniform(0, 360)
            for i in range(rng.randint(3, 5)):
                p = Point(*c)
                if D.contains(p) and not SOL.hit(p.buffer(150)) and not KEEP_U.contains(p):
                    M.decal(FILM_DEC % ('Tracks_0%d' % rng.randint(1, 3)), c[0], c[1], a, 420, 230, depth=140.0,
                            group='Detail/Tracks', sort=1)
                    n['tracks'] += 1
                c = c + dirv(a) * 760.0
                a += rng.uniform(-14, 14)
    for L in LL:
        if not L.get('used') and rng.random() < 0.6:
            slab(L, rng, rng.choice(['B0_WallBaseSoot', 'B0_WallBaseSoot', 'B3_GritApron']), grow=230.0)
            n['soot'] += 1
    return n


def effects(LL):
    """smoulder over burnt lots, two crow flocks, paper litter on the streets"""
    rng = random.Random(1111)
    fx = M.OUTD['fx'] = []

    def far(x, y, d, kind):
        return all(math.hypot(x - f['x'], y - f['y']) > d for f in fx if f['kind'] == kind)
    spots = [L for L in LL if L['dist'] in ('altstadt', 'markt', 'brueckenkopf', 'kirchviertel', 'schussfeld')]
    rng.shuffle(spots)
    left = {'Hero': 2, 'Shell': 6, 'Wisp': 10}
    for L in spots:
        c = L['c']
        kind = next((k for k in ('Hero', 'Shell', 'Wisp') if left[k]), None)
        if kind is None:
            break
        if not far(c[0], c[1], 3400.0, 'smoulder'):
            continue
        fx.append(dict(kind='smoulder', asset=ATMO + kind, x=M.r1(c[0]), y=M.r1(c[1]),
                       z=M.r1(M.gz(*c) + {'Hero': 120, 'Shell': 90, 'Wisp': 60}[kind]), yaw=0.0))
        left[kind] -= 1
    cx, cy = W.REG['marienkirche']['rect']['at']
    for x, y in ((cx - 1500.0, cy - 3000.0), (17500.0, 9000.0)):
        fx.append(dict(kind='crows', asset=CROWS, x=x, y=y, z=M.r1(M.gz(x, y)), yaw=rng.uniform(0, 360)))
    for sid in ('main', 'back_n', 'cross_1', 'cross_2', 'cross_3'):
        ls = LineString(W.STREETS[sid][0])
        for s in np.arange(2500.0, ls.length - 1500.0, 7000.0):
            p, t = M.frame_at(ls, s)
            if M.INPLAY.contains(Point(*p)) and not M.on_bridge(*p, 800) and far(p[0], p[1], 5000.0, 'litter'):
                fx.append(dict(kind='litter', asset=LITTER, x=M.r1(p[0]), y=M.r1(p[1]), z=M.r1(M.gz(*p) + 30), yaw=M.deg(t)))
    return {k: sum(f['kind'] == k for f in fx) for k in ('smoulder', 'crows', 'litter')}


def giftschimmer():
    """the glowing weeds that follow radixite: clumps round the crystal only"""
    rng = random.Random(1112)
    x0, y0 = W.FEAT['res_radix']['at']
    out = {'Grass': [], 'Rosette': [], 'Fireweed': [], 'Mugwort': []}
    for _ in range(9):
        a, r = rng.uniform(0, 2 * math.pi), rng.uniform(900.0, 2500.0)
        c = (x0 + r * math.cos(a), y0 + r * math.sin(a))
        rad = rng.uniform(160.0, 320.0)
        for role, k in (('Grass', int(rad * rad * math.pi / 1e4 * 3.0)), ('Rosette', 6), ('Fireweed', 4), ('Mugwort', 4)):
            for _ in range(k):
                b, q = rng.uniform(0, 2 * math.pi), rad * math.sqrt(rng.random())
                x, y = c[0] + q * math.cos(b), c[1] + q * math.sin(b)
                if STREETS_U.contains(Point(x, y)) or SOL.hit(Point(x, y)):
                    continue
                out[role].append([M.r1(x), M.r1(y), M.r1(M.gz(x, y) - 1.5), round(rng.uniform(0, 360), 1),
                                  round(rng.uniform(0.8, 1.2), 2)])
    M.OUTD['foliage'] = out
    return {k: len(v) for k, v in out.items()}


# ------------------------------------------------------------------------------------------------ run
def run(mod):
    global M, STREETS_U, KEEP_U
    M = mod
    STREETS_U = unary_union(list(M.STREET_POLYS.values()) + [M.TRAM_POLY, M.RAIL_CORRIDOR])
    KEEP_U = unary_union([M.KEEP, M.DEPOT_YARD, M.CRATERS, M.DCRATERS, M.RIVER, M.ACCESS, M.TRAILS])
    # the hill face stays bare: nothing new on the scarp
    xs = np.arange(-30000, 30001, 400.0)
    KEEP_U = unary_union([KEEP_U, LineString(list(zip(xs, W.scarp_mid(xs)))).buffer(W.STEP_RUN + W.BENCH_W / 2 + 200)])
    LL = lots()
    REP['lots'] = len(LL)
    REP['layouts'] = layouts(LL)
    REP['spill_scenes'] = spill_scenes(LL)
    REP['war_wrecks'] = war_wrecks()
    REP['churchyard'] = churchyard()
    REP['yards'] = yards(LL)
    REP['cars'] = cars()
    REP['lamps'] = lamps()
    REP['barriers'] = barriers()
    REP['scrub'] = scrub()
    REP['ground_marks'] = ground_marks(LL)
    REP['effects'] = effects(LL)
    REP['gift'] = giftschimmer()
    furn = [e for e in M.OUTD['bps'] if 'BerlinFurn' in e['bp']]
    REP['furniture'] = dict(pieces=len(furn), kinds=len({e['bp'] for e in furn}))
    # the pale rubble decals and the prints move to the map-local / Film versions (fo_materials.py)
    for d in M.OUTD['decals']:
        n = d['mi'].split('/')[-1]
        if n.startswith('MI_BerlinRubbleDecal_'):
            d['mi'] = FO + 'MI_FO_Rubble_' + n[len('MI_BerlinRubbleDecal_'):]
        elif n.startswith('MI_Decal_Dirt_Prints_'):
            d['mi'] = FILM_DEC % n.replace('MI_Decal_Dirt_', '')
    return REP

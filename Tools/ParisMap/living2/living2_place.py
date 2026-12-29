"""Places the second Paris living set by rule. run(world, spawner) can be run again: it removes only PAR_LIV2_ actors and SpotHost_PARLIV2_ tags.

Uses the rays and distance checks of the first set (../living/living_place.py, a private copy of the module, nothing in it is changed). The first
set's actors count as things that stand there, so their places stay free. Result: Saved/Paris/living2/placed2.json (read by living2_count.py)."""
import array, importlib.util, json, math, random
import unreal

ROOT = "D:/UE5Projects/RTS_Survival/"
spec = importlib.util.spec_from_file_location("living_place_for_set2", ROOT + "Source/Tools/ParisMap/living/living_place.py")
P = importlib.util.module_from_spec(spec); spec.loader.exec_module(P)
OLD, NEW = P.HOME, "/Game/RTS_Survival/Blueprints/Environment/Paris/Living2/BP_PAR_LIV2_"
P.PREFIX, P.FOLDER, P.KEY, P.HOME = "PAR_LIV2_", "Paris/Living2", "PARLIV2_", NEW
SAVED = ROOT + "Saved/Paris/living2/"
OLD_KINDS = ("Awning", "ShutterPair", "QuarantineFlag", "PennantLine", "LampCluster", "Carousel", "StopBell")
KEEP, FLOCKS, GRID, TAKEN = [], [], {}, []
LAST = []      # the places of the map as saved last
FIRES, MORE_FIRES = [], []                 # (x, y, distance to keep) of the fires and smokes of paris-atmosphere on the open map; MORE_FIRES: a trial adds places that are not on its map yet


def span(a, b, step):                                          # the editor's python has no numpy
    return [a + k * step for k in range(int(math.ceil((b - a) / step)))]


def even(a, b, n):
    return [a + (b - a) * k / (n - 1) for k in range(n)]

# places to keep free: (x, y, radius)
ZONES = [(-12500, 29200, 5500), (13000, 24400, 5500), (8500, -28500, 4500), (-4300, -4900, 1300), (14000, 4000, 1300), (-13500, 8000, 1300), (-9000, -10300, 750), (16200, -2700, 750), (-16200, 1600, 750), (-8300, -5000, 1000), (700, 14000, 800),
         (-19800, 32300, 1300), (-6900, 32800, 1300), (18550, 30020, 1300), (8660, 29890, 1300), (-20300, 13500, 1300), (20500, 11500, 1300), (-7300, 16500, 1100), (8800, 12500, 1100), (19000, -32000, 1300), (1800, -32300, 1300)]
LANES = [((-3700, -4400), (4800, -4400), 900), ((-9000, -20700), (2300, -19200), 1000), ((-4700, 24900), (4400, 25300), 900)]

# kind: (radius, slope allowed, [(x, y, yaw, why)]); the first free spot within 14 m of each target is taken
GROUND = {
    "Parachute": (470, 90, [(-18000, -3700, 200, "Champ de Mars, lawn"), (3600, -23700, 100, "west of the Harvest base"), (8200, -11600, 160, "Chaillot gardens"), (17500, 20600, 40, "edge of the square of base 2"), (-5300, 9800, 120, "south quay")]),
    "FieldPost": (360, 60, [(-7600, -18300, 90, "south head of Bir-Hakeim"), (3700, -20900, 90, "north head of Bir-Hakeim"), (12300, -9400, 90, "Kleber"), (13200, -23600, 90, "gate of the Harvest base"), (-5900, 12200, 90, "south quay, Metro")]),
    "LiveCable": (300, 60, [(-12500, 20600, 90, "tram line, St-Germain"), (14600, 17900, 90, "tram line, Champs"), (12100, -11300, 90, "tram line, Kleber"), (-14900, 13500, 90, "tram line, St-Germain north")]),
    "MetroBreath": (260, 40, [(-5200, 14900, 0, "south Metro head"), (6900, 14300, 0, "north Metro head"), (-15100, 18300, 0, "St-Germain"), (9600, -11300, 0, "Kleber")]),
    "PigeonsGround": (330, 45, [(-11900, 6300, 0, "court of the Invalides"), (-5400, 13300, 0, "front of the Orsay"), (12400, 5700, 0, "Etoile"), (5900, 13000, 0, "north quay"), (-13000, 20900, 0, "St-Germain"), (5600, -5300, 0, "north foot of the wreck bridge"), (-17300, -5300, 0, "Champ de Mars"), (-8800, -21900, 0, "south head of Bir-Hakeim")]),
    "Searchlight": (150, 60, [(3500, -27700, 0, "corner of the Harvest base"), (13600, -28800, 180, "corner of the Harvest base"), (-8200, -21500, 60, "south head of Bir-Hakeim"), (6900, 25900, 200, "north head of the Concorde"), (-5000, -7600, 40, "Tower, river side"), (5500, -1800, 180, "north foot of the wreck bridge"), (-4600, 11400, 20, "south quay, Metro"), (10800, 18500, 90, "south of base 2")]),
    "RedMill": (240, 70, [(8900, -12600, 90, "Kleber, north west")]),                       # a one-off
    "StationClock": (200, 60, [(-5500, 15600, 90, "front of the Orsay")]),
    "Carousel": (430, 90, [(9300, -7300, 0, "Chaillot gardens")]),
    "StopBell": (90, 60, [(-12500, 15800, 90, "St-Germain"), (12000, -10000, 90, "Kleber")]),
    "LampCluster": (90, 60, [(-15000, 19500, 0, "St-Germain"), (12100, -13200, 0, "Kleber"), (-5000, 9300, 0, "south quay"), (9300, -9300, 0, "Kleber"), (5100, -17800, 0, "Bir-Hakeim, north"), (-9900, -19200, 0, "Bir-Hakeim, south")]),
    "QuarantineFlag": (90, 60, [(-7500, -21600, 35, "Bir-Hakeim, south"), (2900, -20700, 35, "Bir-Hakeim, north"), (13500, -26500, 35, "fence of the Harvest base"), (3600, -30200, 35, "fence of the Harvest base"), (5300, -2700, 35, "north foot of the wreck bridge"), (12200, -9900, 35, "Kleber")]),
    "PennantLine": (130, 110, [(5400, 12100, 0, "north quay"), (-5200, 16100, 0, "south quay"), (4000, -19900 - 1500, 0, "Bir-Hakeim, north"), (4000, -25200, 0, "fence of the Harvest base")]),
}
# places where a wall piece or a roof piece is wanted: (x, y, reach, how many of each)
WANTED = [("base 1", -12800, 24300, 4200, 1), ("base 2", 13000, 18300, 5600, 2), ("St-Germain", -13800, 18000, 3000, 2), ("Kleber", 10900, -11200, 3300, 2), ("Bir-Hakeim north", 2800, -22300, 3300, 1), ("Bir-Hakeim south", -11500, -20500, 3300, 1),
          ("Harvest base", 13800, -27500, 3300, 1), ("Harvest base west", 1800, -26500, 3000, 1), ("Invalides", -13000, 4500, 3300, 1), ("Orsay", -5800, 15500, 3500, 1), ("Champs", 13300, 13000, 3300, 1), ("wreck bridge", 6000, -6500, 4300, 2), ("Tower", -11800, -7300, 3500, 1), ("river, Metro", -6000, 10300, 3300, 1), ("Arc", 11500, 500, 3000, 1), ("Champ de Mars", -15800, -9000, 3300, 1)]
# name, centre, height over the ground of the centre, half axes, yaw, birds, extra
FLIGHTS = [("FlockPigeons", (13800, 3600), 1700, (3000, 2600), 0, 22, "round the Arc"), ("FlockPigeons", (-12700, 7700), 1450, (1900, 2300), 0, 22, "court of the Invalides"), ("FlockPigeons", (-12300, 28200), 1350, (2700, 2000), 20, 22, "square of base 1"),
           ("FlockPigeons", (13000, 23300), 1450, (2600, 1900), -15, 22, "square of base 2"), ("FlockPigeons", (-13800, 18300), 1900, (1000, 3000), 0, 22, "St-Germain"), ("FlockPigeons", (900, -3900), 1500, (2600, 1700), 10, 22, "wreck bridge"),
           ("FlockPigeons", (10900, -11000), 1300, (1000, 1500), 0, 22, "Kleber"), ("FlockPigeons", (8350, -28800), 1500, (900, 1500), 0, 22, "Harvest base"), ("FlockPigeons", (-3850, -20000), 1250, (1700, 1000), 8, 22, "Bir-Hakeim"),
           ("FlockRiver", (100, 11800), 1050, (1300, 3300), 2, 18, "along the Seine, Metro"), ("FlockRiver", (200, 20200), 1050, (1300, 3300), 2, 18, "along the Seine, east"), ("FlockRiver", (-2300, -15200), 1050, (1500, 3600), 14, 18, "along the Seine, west"),
           ("FlockPigeons", (-16700, -4000), 1250, (1200, 1200), 0, 22, "lawn of the Champ de Mars"), ("FlockStork", (-16500, -4200), 1700, (850, 850), 0, 2, "over the Champ de Mars"), ("FlockStork", (-600, 12900), 1500, (850, 850), 0, 2, "over the river, Metro")]
SPOTS = [("TowerIron", (-8300, -5000), 1500, "iron of the Tower"), ("NaveWind", (-15900, 8000), 700, "broken nave of the Invalides"), ("BridgeWind", (600, -4400), -100, "under the wreck bridge"), ("BridgeWind", (-3850, -20000), -100, "under Bir-Hakeim"),
         ("BridgeWind", (-140, 25000), -100, "under the Concorde"), ("MetroEmpty", (-3600, 14000), 100, "south Metro stair"), ("MetroEmpty", (4900, 14000), 100, "north Metro stair")]


def seg(p, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]; t = max(0.0, min(1.0, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / (dx * dx + dy * dy)))
    return math.hypot(p[0] - a[0] - t * dx, p[1] - a[1] - t * dy)


# Building ground of the Soviet base (coordinator, 26 Dec): centre and size in metres; 2.6 m more all round stay free.
SOVIET_YARDS = [(48.5, -278.5, 42.7, 47.7), (112.0, -330.0, 36.2, 35.8), (49.0, -327.0, 23.0, 41.7), (50.0, -239.5, 24.0, 21.0), (97.5, -254.5, 21.5, 21.2), (11.0, -307.0, 26.0, 13.2),
                (114.4, -287.6, 35.6, 37.7), (85.0, -326.0, 10.6, 20.0), (73.0, -326.0, 10.6, 20.0)]      # Saved/Paris/mission/base_ground/terrain_order.md, 26 Dec 01:50


def yard_tall():
    """Heights (cm) of these buildings, in the same order, measured by req_yardheights.py."""
    t = json.load(open(SAVED + "yard_heights.json")); return [t[n] for n in ("refinery", "research", "airdrop", "fuel", "crane", "mortar", "factory", "barracks", "barracks")]


YARD_TALL = yard_tall()


# how far a piece really reaches from its middle, cm (from the mesh, with its size on the map); the search radius of some kinds is smaller
REACH = {"PennantLine": 410.0, "Parachute": 820.0, "MetroBreath": 450.0, "LiveCable": 340.0, "FieldPost": 350.0, "LampCluster": 190.0, "Carousel": 600.0, "QuarantineFlag": 190.0, "Searchlight": 190.0, "StopBell": 110.0}


def in_yard(x, y, radius):
    return any(math.hypot(max(abs(x / 100 - a) - w / 2, 0), max(abs(y / 100 - b) - h / 2, 0)) * 100 < radius + 260.0 for a, b, w, h in SOVIET_YARDS)


# where terrain puts the loose pieces it takes out of the building ground (cm): 6 m round each stay free
NEW_STORES = [(7040, -24060), (2900, -34050), (1780, -29250), (13600, -33100), (16270, -33850), (17500, -33800), (18760, -33800), (1900, -28450)]


def allowed(layout, x, y, radius):
    return (not in_yard(x, y, radius) and all(math.hypot(x - a, y - b) > 600.0 + radius for a, b in NEW_STORES) and all(math.hypot(x - a, y - b) > r + radius for a, b, r in ZONES) and all(seg((x, y), a, b) > w / 2 + radius for a, b, w in LANES)
            and P.off_roads(layout, x, y, radius + 40.0) and all(math.hypot(x - a, y - b) > radius + r + 300 for a, b, r in KEEP) and abs(x) < 23500 and abs(y) < 35500)


def fire_near(x, y, radius=0.0):
    return any(math.hypot(x - a, y - b) < max(r, radius + 150.0) for a, b, r in FIRES)


def spiral(x, y, reach=1500.0, step=150.0):
    yield x, y
    for k in range(1, int(reach / step) + 1):
        n = 6 * k
        for i in range(n): yield x + k * step * math.cos(2 * math.pi * i / n + k), y + k * step * math.sin(2 * math.pi * i / n + k)


SUN_LINE = (0.500, 0.866, 0.6745)          # horizontal direction to the sun and its rise per cm (sun yaw -120, pitch -34)
CAMERA_LINE = (0.0, 1.0, 2.747)            # the game camera stands east of what it shows, 70 degrees up


def free_line(x, y, dx, dy, rise):
    """Is the way from 2 m above the ground to the sun or the camera free of houses? From the measured heights."""
    z = height(x, y) + 200.0
    return all(height(x + dx * t, y + dy * t) < z + rise * t for t in even(200.0, 3400.0, 22))


def open_rays(x, y, tall=450.0):
    """The same with real rays against the houses: the 2 m grid above misses thin standing walls. The sun must reach the middle and the top, the camera must see foot, middle and top."""
    z = P.ground(x, y); z = height(x, y) if z is None else z
    clear = lambda line, up, side: P.ray((x + side, y, z + up), (x + side + line[0] * 9000.0, y + line[1] * 9000.0, z + up + line[2] * 9000.0)) is None
    return all(clear(SUN_LINE, up, 0.0) for up in (tall * 0.5, tall)) and all(clear(CAMERA_LINE, up, side) for up in (40.0, tall * 0.5, tall) for side in (-60.0, 60.0))


SEEN = {"PennantLine": 380.0, "Parachute": 480.0}      # wide things and their half width: a chimney wall hid one of each from the camera (pictures of 26 Dec 06:07)


def seen(x, y, half):
    """Does the game camera see it from side to side? At least 5 of 6 real rays, 0.8 and 2.2 m over the ground."""
    z = P.ground(x, y); z = height(x, y) if z is None else z
    return sum(P.ray((x + s, y, z + up), (x + s, y + CAMERA_LINE[1] * 9000.0, z + up + CAMERA_LINE[2] * 9000.0)) is None for s in (-half, 0.0, half) for up in (80.0, 220.0)) >= 5


IN_LIGHT = ("LiveCable", "StationClock", "LampCluster")
# Street things stand at the kerb, at most this far (cm) from the free strip of the road. Before, some stood in ruined courts, thin and grey in the ground fog, where nobody could see them.
AT_KERB = {"LampCluster": 450.0, "LiveCable": 750.0}
BIGGER = {"LampCluster": 1.3, "LiveCable": 1.25}      # thin things need the size to be seen from 28 m


def walls_around(x, y):
    """On how many of the four sides stand ruined walls (2 m and higher, within 16 m, at least 2 of 4 rays)? 3 and more is a court, also when one wall is missing."""
    z = height(x, y) + 200.0; hit = [any(height(x + r * math.cos((k - 1.5) * math.pi / 8), y + r * math.sin((k - 1.5) * math.pi / 8)) > z for r in range(300, 1601, 150)) for k in range(16)]
    return sum(sum(hit[4 * side:4 * side + 4]) >= 2 for side in range(4))


WIDER = ("StopBell", "PigeonsGround", "Parachute", "PennantLine")      # crowded place: look 35 m round instead of 22 m, not in a court


def old_places():
    """(kind, target number) -> (x, y, yaw) on the map as saved last (placed2.json). A piece stays there as long as the place passes the rules."""
    free = [p for p in LAST if p["kind"] in GROUND]; out = {}
    for kind, (_, _, targets) in GROUND.items():
        pairs = sorted((math.hypot(p["at"][0] - x, p["at"][1] - y), n, k) for n, (x, y, _, why) in enumerate(targets) for k, p in enumerate(free) if p["kind"] == kind and p["why"] == why); used = set()
        for _, n, k in pairs:
            if (kind, n) not in out and k not in used: out[kind, n] = (free[k]["at"][0], free[k]["at"][1], free[k]["yaw"]); used.add(k)
    return out


def passes(layout, kind, x, y, radius):
    return (allowed(layout, x, y, radius) and not in_yard(x, y, REACH.get(kind, radius)) and not fire_near(x, y, radius) and (kind not in IN_LIGHT or free_line(x, y, *SUN_LINE) and free_line(x, y, *CAMERA_LINE) and open_rays(x, y)) and (kind not in SEEN or seen(x, y, SEEN[kind])) and (kind not in AT_KERB or walls_around(x, y) < 3))


def place_ground(layout):
    size = lambda kind, why: GROUND[kind][0] * (1.4 if kind == "Parachute" and "base 2" in why else 1.0)
    old = old_places(); hold = {q: (v[0], v[1], size(q[0], GROUND[q[0]][2][q[1]][3])) for q, v in old.items() if passes(layout, q[0], v[0], v[1], size(q[0], GROUND[q[0]][2][q[1]][3]))}; print("old ground places", len(old), "pass the rules", len(hold), "| not:", sorted(set(old) - set(hold)))
    for kind, (base_radius, slope, targets) in GROUND.items():
        for number, (x, y, yaw, why) in enumerate(targets):
            radius = size(kind, why); mine = hold.pop((kind, number), None)
            if mine:
                before = len(P.REPORT["skipped"]); a = P.on_ground(kind, [old[kind, number]], radius, why, 0.0, slope)
                if a:
                    if kind == "Parachute" and "base 2" in why: a.set_actor_scale3d(unreal.Vector(1.4, 1.4, 1.4))
                    if kind in BIGGER: a.set_actor_scale3d(unreal.Vector(*[BIGGER[kind]] * 3))
                    at = a.get_actor_location(); KEEP.append((at.x, at.y, radius)); continue
                print("old place no longer free:", P.REPORT["skipped"][before:]); del P.REPORT["skipped"][before:]
            turns = (0, 90) if kind == "PennantLine" else (0,)
            spots = [(px, py, yaw + t) for px, py in spiral(x, y, 3500.0 if kind in AT_KERB else 2200.0) if allowed(layout, px, py, radius) and not fire_near(px, py, radius) for t in turns[:1]]
            if kind in AT_KERB: spots = [q for q in spots if walls_around(q[0], q[1]) < 3]      # never in a court
            spots = [q for q in spots if not in_yard(q[0], q[1], REACH.get(kind, radius)) and all(math.hypot(q[0] - a, q[1] - b) > radius + c + 300 for a, b, c in hold.values())]      # leave the old places of the others free
            spots = sorted(spots, key=lambda s: math.hypot(s[0] - x, s[1] - y) + (0 if free_line(s[0], s[1], *SUN_LINE) else 1200) + (0 if free_line(s[0], s[1], *CAMERA_LINE) else 1800))[:260]      # sunny and seen by the camera first
            if kind in IN_LIGHT: spots = [q for q in spots if free_line(q[0], q[1], *SUN_LINE) and free_line(q[0], q[1], *CAMERA_LINE)]      # not in deep shadow, not behind a house
            if kind in AT_KERB:      # at the kerb first, then any other open place
                spots.sort(key=lambda q: P.off_roads(layout, q[0], q[1], radius + 40.0 + AT_KERB[kind]))
            if kind in SEEN: spots = [q for q in spots if seen(q[0], q[1], SEEN[kind])]
            if kind in IN_LIGHT:
                clear = [q for q in spots if open_rays(q[0], q[1])]; print("rays", kind, number, why, "| spots", len(spots), "really open", len(clear), "" if clear else "| NONE, kept the weaker rule"); spots = clear or spots
            if not spots and kind in IN_LIGHT: P.skip(kind, why + ": no free sunny spot that the camera sees"); continue
            wide = lambda: [(px, py, yaw) for px, py in spiral(x, y, 3500.0) if math.hypot(px - x, py - y) > 2150.0 and allowed(layout, px, py, radius) and not in_yard(px, py, REACH.get(kind, radius)) and not fire_near(px, py, radius) and walls_around(px, py) < 3 and free_line(px, py, *CAMERA_LINE) and (kind not in SEEN or seen(px, py, SEEN[kind])) and all(math.hypot(px - a, py - b) > radius + c + 300 for a, b, c in hold.values())]
            if not spots and kind in WIDER: spots = wide()[:260]
            if not spots: P.skip(kind, why + ": only roads, bases or crowns there"); continue
            a = P.on_ground(kind, spots, radius, why, 0.0, slope)
            if a is None and kind in WIDER:
                far = wide()
                if far: P.REPORT["skipped"].pop(); a = P.on_ground(kind, far[:260], radius, why, 0.0, slope)
            if a and kind == "Parachute" and "base 2" in why: a.set_actor_scale3d(unreal.Vector(1.4, 1.4, 1.4))      # a big canopy, 10 m, the only ground mover in that view
            if a and kind in BIGGER: a.set_actor_scale3d(unreal.Vector(*[BIGGER[kind]] * 3))
            if a: at = a.get_actor_location(); KEEP.append((at.x, at.y, radius))


# ---- walls and roofs ---------------------------------------------------------------------------------------------------------------
def load_grid():
    d = json.load(open(SAVED + "survey.json")); h = array.array("f"); h.frombytes(open(SAVED + "heights.f32", "rb").read()); w = array.array("i"); w.frombytes(open(SAVED + "heights_who.i32", "rb").read()); GRID.update(d, H=h, W=w)


def height(x, y):
    i, j = int(round((x - GRID["x0"]) / GRID["step"])), int(round((y - GRID["y0"]) / GRID["step"]))
    return GRID["H"][min(max(j, 0), GRID["ny"] - 1) * GRID["nx"] + min(max(i, 0), GRID["nx"] - 1)]


def stays(x, y):
    """Is the top here a back wall or a landmark? They cannot be destroyed; a CITY_ house can, and then sinks."""
    i, j = int(round((x - GRID["x0"]) / GRID["step"])), int(round((y - GRID["y0"]) / GRID["step"])); k = GRID["W"][min(max(j, 0), GRID["ny"] - 1) * GRID["nx"] + min(max(i, 0), GRID["nx"] - 1)]
    return k >= 0 and GRID["who"][k].startswith(("BACK_", "PAR_"))


def fit(rows):
    """Plane depth = a*l + b*z + c through measured points -> (a, b, c, largest miss)."""
    n = len(rows); ml, mz, md = (sum(r[k] for r in rows) / n for k in range(3))
    ll, zz, lz = sum((r[0] - ml) ** 2 for r in rows), sum((r[1] - mz) ** 2 for r in rows), sum((r[0] - ml) * (r[1] - mz) for r in rows)
    ld, zd = sum((r[0] - ml) * (r[2] - md) for r in rows), sum((r[1] - mz) * (r[2] - md) for r in rows); det = ll * zz - lz * lz
    a, b = (ld * zz - zd * lz) / det, (zd * ll - ld * lz) / det; c = md - a * ml - b * mz
    return a, b, c, max(abs(a * r[0] + b * r[1] + c - r[2]) for r in rows)


def wall_spots(x, y, reach):
    """Tall faces near (x, y), the ones that look at the camera (+Y) first: (rank, x, y, outward direction, top)."""
    out = []
    for gx in span(x - reach, x + reach, 200.0):
        for gy in span(y - reach, y + reach, 200.0):
            top = height(gx, gy)
            if top < 850: continue
            for d, rank in (((0, 1), 0), ((1, 0), 1), ((-1, 0), 1)):
                low = max(height(gx + d[0] * 400, gy + d[1] * 400), height(gx + d[0] * 700, gy + d[1] * 700))
                if top - low > 700: out.append((rank, math.hypot(gx - x, gy - y), gx, gy, d, top, low))
    return sorted(out, key=lambda s: (s[0], s[1]))


def hang(kind, spot, wide, tall):
    """Tries a face wide x tall (cm) under the top of the wall. Windows behind the cloth are allowed, balconies and mouldings that stand out are not. -> pose or None."""
    _r, _q, x, y, d, top, low = spot
    ox, oy = x + d[0] * 700.0, y + d[1] * 700.0
    for drop in (60.0, 160.0, 280.0, 420.0):
        z1 = top - drop
        if z1 - tall < low + 250.0: return None
        rows = []
        for z in reversed(even(z1 - tall, z1, 7)):                          # the top row first: it must hold the beam
            for l in even(-wide / 2, wide / 2, 5):
                sx, sy = ox - d[1] * l, oy + d[0] * l; h = P.ray((sx, sy, z), (sx - d[0] * 1200.0, sy - d[1] * 1200.0, z))
                ours = h is not None and (not hasattr(h[2], "get_actor_label") or h[2].get_actor_label().startswith("PAR_L"))
                rows.append((l, z, 1200.0 if h is None else 0.0 if ours else h[3], None if h is None or ours else h[2]))
        near = sorted(r[2] for r in rows)[len(rows) // 5]; on = [r for r in rows if abs(r[2] - near) < 40.0 and r[3] is not None]
        if near < 60.0 or len(on) < 0.6 * len(rows) or sum(1 for r in rows[:5] if r in on) < 4: continue
        host = max(set(r[3] for r in on), key=lambda q: sum(1 for r in on if r[3] == q)); on = [r for r in on if r[3] == host]
        if len(on) < 0.5 * len(rows): continue
        a, b, c, _miss = fit(on); off = sorted(abs(a * r[0] + b * r[1] + c - r[2]) for r in on)
        if off[int(0.9 * len(off))] < 16.0 and all(r[2] > a * r[0] + b * r[1] + c - 18.0 for r in rows) and abs(a) < 0.5 and abs(b) < 0.06:
            depth = b * z1 + c - 10.0; nx, ny = d[0] - d[1] * a, d[1] + d[0] * a
            return ox - d[0] * depth, oy - d[1] * depth, z1, math.degrees(math.atan2(ny, nx)), host
    return None


def hang_plain(spot, wide=380.0, tall=720.0):
    """The stricter first test: an unbroken wall, 4 x 5 points within 16 cm. Finds blind walls whose edges the test above dislikes."""
    _r, _q, x, y, d, top, low = spot; ox, oy = x + d[0] * 700.0, y + d[1] * 700.0
    for drop in (60.0, 160.0, 280.0):
        z1 = top - drop; rows, host = [], None
        if z1 - tall < low + 250.0: return None
        for l in even(-wide / 2, wide / 2, 4):
            for z in even(z1 - tall, z1, 5):
                sx, sy = ox - d[1] * l, oy + d[0] * l; h = P.ray((sx, sy, z), (sx - d[0] * 1200.0, sy - d[1] * 1200.0, z))
                if h is None or not hasattr(h[2], "get_actor_label") or h[2].get_actor_label().startswith("PAR_L"): return None
                host = host or h[2]; rows.append((l, z, h[3]))
                if h[2] != host: return None
        a, b, c, miss = fit(rows)
        if miss < 16.0 and abs(a) < 0.5 and abs(b) < 0.06:
            depth = b * z1 + c - 6.0; nx, ny = d[0] - d[1] * a, d[1] + d[0] * a; return ox - d[0] * depth, oy - d[1] * depth, z1, math.degrees(math.atan2(ny, nx)), host
    return None


VIEWS = [(-12800, 27500), (13000, 22800), (-7000, -4600), (700, -4400), (13800, 3200), (-14000, 8000), (-3850, -20000), (-800, 12600), (-13800, 19000), (10800, -11500), (-15500, -4800), (8500, -28500)]    # = living2_count.py; what the player sees there


def in_a_view(s):
    """Is a piece under the top of this wall inside one of the 12 pictures, with a free way to the camera?"""
    if not any(abs(s[2] - x) < 5500.0 and -3900.0 < s[3] - y < 1900.0 for x, y in VIEWS): return False
    x, y, z = s[2] + s[4][0] * 300.0, s[3] + s[4][1] * 300.0, s[5] - 400.0
    return all(height(x, y + t) < z + 1.6 * t for t in even(200.0, 2400.0, 12))


def window(spot):
    """A window 80-190 cm wide high in the wall; -> middle of its lintel."""
    _r, _q, x, y, d, top, low = spot; ox, oy = x + d[0] * 700.0, y + d[1] * 700.0
    def depth(l, z):
        sx, sy = ox - d[1] * l, oy + d[0] * l; h = P.ray((sx, sy, z), (sx - d[0] * 1300.0, sy - d[1] * 1300.0, z)); return (h[3], h[2]) if h and hasattr(h[2], "get_actor_label") else (1300.0, None)
    for z in span(low + 780.0, top - 60.0, 90.0):
        lat = span(-200, 201, 20.0); row = [depth(l, z) for l in lat]; front = sorted(r[0] for r in row)[len(row) // 4]; on = [r[1] is not None and abs(r[0] - front) < 25 for r in row]; i = 0
        while i < len(on):
            if on[i]: i += 1; continue
            j = i
            while j < len(on) and not on[j]: j += 1
            if i > 1 and j < len(on) - 1 and 80 <= (j - i) * 20 <= 190:
                m = (lat[i - 1] + lat[j]) / 2
                for up in range(0, 200, 15):
                    q = depth(m, z + up)
                    if q[1] is not None and abs(q[0] - front) < 25: return ox - d[1] * m - d[0] * front, oy + d[0] * m - d[1] * front, z + up, math.degrees(math.atan2(d[1], d[0])), row[j][1]
            i = j
    return None


def roof(x, y, reach):
    """A flat or sloping roof patch 3.2 x 4.2 m. +X of the piece runs down the slope."""
    tries = []
    for gx in span(x - reach, x + reach, 200.0):
        for gy in span(y - reach, y + reach, 200.0):
            h = [height(gx + a, gy + b) for a in (-200, 0, 200) for b in (-200, 0, 200)]
            if min(h) > 450 and max(h) - min(h) < 260: tries.append((max(h) - min(h), math.hypot(gx - x, gy - y), gx, gy))
    for _s, _q, gx, gy in sorted(tries, key=lambda t: t[1])[:160]:
        rows, host = [], None
        for a in (-200, -100, 0, 100, 200):
            for b in (-200, -100, 0, 100, 200):
                h = P.ray((gx + a, gy + b, 5000.0), (gx + a, gy + b, 300.0))
                if h is None or not hasattr(h[2], "get_actor_label") or isinstance(h[2], unreal.LandscapeProxy) or h[2].get_actor_label().startswith("PAR_L"): rows = []; break
                rows.append((a, b, h[0].z)); host = host or h[2]
            if not rows: break
        if not rows: continue
        a, b, c, miss = fit(rows); steep = math.hypot(a, b)
        if miss < 14.0 and steep < 0.75:
            yaw = math.degrees(math.atan2(-b, -a)) if steep > 0.03 else 90.0; pitch = -math.degrees(math.atan(steep)) if steep > 0.03 else 0.0; r = math.radians(yaw); back = 200.0 * math.cos(math.radians(pitch))
            return gx - math.cos(r) * back, gy - math.sin(r) * back, c + 200.0 * math.sin(math.radians(-pitch)) + 14.0, yaw, pitch, host
    return None


def perch(x, y, reach):
    """The highest small top near (x, y), at most 30 m up, for the stork's nest."""
    best = None
    for gx in span(x - reach, x + reach, 200.0):
        for gy in span(y - reach, y + reach, 200.0):
            t = height(gx, gy)
            if 900 < t < 3000 and (best is None or t > best[0]):
                z = [P.ray((gx + a, gy + b, 5000.0), (gx + a, gy + b, 300.0)) for a, b in ((0, 0), (45, 0), (-45, 0), (0, 45), (0, -45))]
                if all(z) and max(h[0].z for h in z) - min(h[0].z for h in z) < 30.0: best = (t, gx, gy, min(h[0].z for h in z), z[0][2])
    return best


# where the wall must be behind a piece: (sideways cm, height cm, how many of the points). Used for curtains here and for all wall pieces by the check before the save (living2_air.py)
WALL = {"WallBanner": ([-150, -75, 0, 75, 150], -15.0, 4), "Awning": ([-180, -90, 0, 90, 180], 0.0, 4), "Curtain": ([-100, -80, 0, 80, 100], 6.0, 1), "ShutterPair": ([-120, -100, -85, 85, 100, 120], 40.0, 2)}
HOUSE = ("CITY_H_", "BACK_", "PAR_")                             # not a tree, a lamp or a heap


def behind(kind, x, y, z, yaw, size):
    """-> (hits [(cm from the piece, actor)], misses)"""
    q = math.radians(yaw); nx, ny = math.cos(q), math.sin(q); across, dz, _need = WALL[kind]; hits, miss = [], []
    for l in across:
        px, py = x - ny * l * size, y + nx * l * size; seen = []
        for out in (60.0, 30.0, 300.0):                                     # a moulding or a neighbour can cover one of the starts
            h = P.ray((px + nx * out, py + ny * out, z + dz), (px - nx * 160, py - ny * 160, z + dz)); seen.append((round(h[3] - out), h[2]) if h else (999, None))
        good = [k for k in seen if abs(k[0]) < 45]
        if good: hits.append(good[0])
        else: miss.append((l, [(k[0], k[1].get_actor_label() if k[1] else None) for k in seen]))
    return hits, miss


def holds(kind, x, y, z, yaw, host):
    hits, _m = behind(kind, x, y, z, yaw, 1.0)
    return len(hits) >= WALL[kind][2] and any(h[1] == host for h in hits) and host.get_actor_label().startswith(HOUSE)


def place_walls():
    taken = []
    far = lambda x, y, gap=900.0: all(math.hypot(x - a, y - b) > gap for a, b in taken)
    for name, x, y, reach, n in WANTED:
        spots = sorted(wall_spots(x, y, reach), key=lambda s: (not in_a_view(s), s[0], not stays(s[2], s[3]), s[1])); done = {"WallBanner": 0, "Curtain": 0, "Awning": 0}
        for s in spots[:420]:
            if done["WallBanner"] >= n: break
            if not far(s[2], s[3]) or fire_near(s[2], s[3]): continue
            p = None
            for big in (1.5, 1.25, 1.0):                                    # as big as the wall allows: 10.5, 8.8 or 7 m
                p = p or hang("WallBanner", s, 380.0 * big, 720.0 * big); size = big
                if p: break
            p = p or hang_plain(s)
            if p: P.spawn("WallBanner", p[0], p[1], p[2], p[3], p[4], why="%s, %.1f m%s%s" % (name, 7 * size, ", faces the camera" if s[0] == 0 else "", ", in one of the 12 views" if in_a_view(s) else "")).set_actor_scale3d(unreal.Vector(size, size, size)); taken.append((s[2], s[3])); done["WallBanner"] += 1
        for s in spots[:420]:
            if done["Curtain"] >= n: break
            if not far(s[2], s[3], 700.0) or fire_near(s[2], s[3]): continue
            p = window(s)
            if p and not holds("Curtain", *p): p = None                     # one hung on a tree, one in front of nothing (25 Dec)
            if p: P.spawn("Curtain", p[0], p[1], p[2], p[3], p[4], why=name); taken.append((s[2], s[3])); done["Curtain"] += 1
        for k in ("WallBanner", "Curtain"):
            if done[k] < n: P.skip(k, "%s: %d of %d walls fitted (%d faces tried)" % (name, done[k], n, len(spots)))
    for name, x, y, reach in (("St-Germain", -13500, 15500, 3500), ("Kleber", 11000, -13000, 3500)):
        b = perch(x, y, reach)
        if b: P.spawn("StorkNest", b[1], b[2], b[3], 70.0, b[4], why="highest top, " + name)
        else: P.skip("StorkNest", name + ": no small high top")


# ---- the big pieces ------------------------------------------------------------------------------------------------------------------
# a point on the deck or the quay, the direction out over the river bed, scale, why. The path on the bed (x = 600 under the wreck bridge, -2500 at Bir-Hakeim) stays free
TARPS = [(1900, -4400, (0, 1), 1.15, "wreck bridge, east side"), (-1300, -4400, (0, 1), 1.0, "wreck bridge, east side"), (2500, -4400, (0, -1), 1.0, "wreck bridge, west side"),
         (-1300, -19700, (0, 1), 1.15, "Bir-Hakeim, east side"), (-5000, -20100, (0, 1), 1.0, "Bir-Hakeim, east side"), (4900, 10600, (-1, 0), 1.0, "north quay"), (-3300, 10900, (1, 0), 1.0, "south quay")]
PATH = [((393, -5689), (689, -3299)), ((-2074, -18890), (-2894, -21153)), ((1125, 7131), (669, 14347)), ((2872, 14139), (-1501, 14000))]


def edge(x, y, d):
    """The edge of a deck or quay near (x, y), 8 m wide, with 10 m of free air over the river bed in front -> (x, y, z, yaw, roll, host) or None."""
    rows, host = [], None
    for l in (-400.0, -200.0, 0.0, 200.0, 400.0):
        last = None
        for s in span(0.0, 2600.0, 40.0):
            sx, sy = x - d[1] * l + d[0] * s, y + d[0] * l + d[1] * s; h = P.ray((sx, sy, 1500.0), (sx, sy, -900.0))
            if h is None: return None
            if h[0].z > 260.0: return None                                  # a pier or a mast stands here
            if h[0].z > -170.0: last = (s, h[0].z, h[2])
            elif last and s - last[0] > 160.0: break
        if last is None: return None
        rows.append((l, last[0], last[1])); host = last[2]
        for far in (250.0, 500.0, 800.0, 1050.0):                           # only the bed under the cloth
            s = last[0] + far; h = P.ray((x - d[1] * l + d[0] * s, y + d[0] * l + d[1] * s, 1500.0), (x - d[1] * l + d[0] * s, y + d[0] * l + d[1] * s, -900.0))
            if h is None or h[0].z > -330.0: return None
    n = 5.0; ml, ms, mz = 0.0, sum(r[1] for r in rows) / n, sum(r[2] for r in rows) / n; ll = sum(r[0] ** 2 for r in rows)
    a, c = sum(r[0] * (r[1] - ms) for r in rows) / ll, sum(r[0] * (r[2] - mz) for r in rows) / ll
    if max(abs(ms + a * r[0] - r[1]) for r in rows) > 45.0 or max(abs(mz + c * r[0] - r[2]) for r in rows) > 40.0 or abs(c) > 0.25: return None
    s = ms + 20.0; nx, ny = d[0] + d[1] * a, d[1] - d[0] * a                # the outward direction square to the measured line
    return x + d[0] * s, y + d[1] * s, mz + 4.0, math.degrees(math.atan2(ny, nx)), -math.degrees(math.atan(c)), host


def place_tarps():
    fires = [a.get_actor_location() for a in P.actors_sub().get_all_level_actors() if a.get_actor_label().startswith("PAR_ATMO_")]
    for x, y, d, size, why in TARPS:
        got = None
        for k in sorted(span(-1500.0, 1501.0, 150.0), key=abs):             # along the edge
            q = (x + abs(d[1]) * k, y + abs(d[0]) * k)
            if any(seg((q[0] + d[0] * 700, q[1] + d[1] * 700), a, b) < 460.0 + 420.0 * size for a, b in PATH): continue
            if any(math.hypot(f.x - q[0] - d[0] * 700, f.y - q[1] - d[1] * 700) < 1100.0 for f in fires) or any(math.hypot(q[0] - a, q[1] - b) < 1400.0 for a, b, _r in TAKEN): continue
            got = edge(q[0], q[1], d)
            if got: break
        if not got: P.skip("BigTarp", why + ": no straight free edge"); continue
        P.spawn("BigTarp", got[0], got[1], got[2], got[3], got[5], roll=got[4], why=why).set_actor_scale3d(unreal.Vector(size, size, size)); TAKEN.append((got[0], got[1], 500.0))


# in the opening of the Tower's east arch: free for 10 m round it and seen by the camera (found in the model). x, y, z from the Tower's middle
TOWER_HANGS = [("LiftCage", (-700.0, 2450.0, 2440.0), 1.0, 640.0, 1210.0, 320.0, "crown of the Tower's east arch"), ("WallBanner", (520.0, 2512.0, 2462.0), 1.7, 60.0, 1190.0, 0.0, "crown of the Tower's east arch, 11.9 m")]


def place_tower_iron():
    """Checks the two places against the mesh, because the Tower has no collision: iron within 1.2 m to hang from, free air below."""
    iron, host = [], None
    for a, tris in P.world_triangles("ParisTower_"):
        at = a.get_actor_location()
        if "Stump" not in a.get_actor_label(): continue
        host = a
        for t in tris:
            if max(q[1] for q in t) < at.y + 1200.0 or max(q[2] for q in t) < 900.0 or min(q[2] for q in t) > 3000.0 or max(q[0] for q in t) < at.x - 1700.0 or min(q[0] for q in t) > at.x + 1700.0: continue
            for u, v in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
                n = max(1, int(math.dist(u, v) / 60.0)); iron += [tuple(u[k] + (v[k] - u[k]) * i / n for k in range(3)) for i in range(n)]
    if host is None: P.skip("LiftCage", "no Tower on this map"); return
    at = host.get_actor_location()
    for kind, (dx, dy, dz), size, z0, z1, room, why in TOWER_HANGS:
        x, y, z = at.x + dx, at.y + dy, at.z + dz; hold = min(math.dist(q, (x, y, z)) for q in iron)
        free = min([math.hypot(q[0] - x, q[1] - y) for q in iron if z - z1 < q[2] < z - z0] or [999.0]) if room else min([abs(q[0] - x) for q in iron if z - z1 < q[2] < z - z0 and y + 10.0 < q[1] < y + 700.0] or [999.0])
        if hold > 120.0 or free < (room or 330.0): P.skip(kind, "%s: iron %d cm away, free %d cm" % (why, hold, free)); continue
        P.spawn(kind, x, y, z, 90.0, host, why="%s; free %d cm" % (why, free)).set_actor_scale3d(unreal.Vector(size, size, size))


# ---- birds and sound spots ---------------------------------------------------------------------------------------------------------
TOWER = (-8300, -5000, 3300, 3900.0)                                   # no collision there, so the rays do not see it: x, y, radius, height


def clear_path(centre, axes, yaw, band):
    """Highest thing under the band the birds use."""
    q, top = math.radians(yaw), -9999.0
    for t in even(0, 2 * math.pi, 240):
        for k in (-1.0, -0.5, 0.0, 0.5, 1.0):
            a, b = axes[0] + k * band, axes[1] + k * band; x = centre[0] + a * math.cos(t) * math.cos(q) - b * math.sin(t) * math.sin(q); y = centre[1] + a * math.cos(t) * math.sin(q) + b * math.sin(t) * math.cos(q)
            top = max(top, height(x, y), height(x + 150, y), height(x - 150, y), height(x, y + 150), height(x, y - 150))
            if math.hypot(x - TOWER[0], y - TOWER[1]) < TOWER[2]: top = max(top, TOWER[3])
            for (c, d, w, h), tall in zip(SOVIET_YARDS, YARD_TALL):      # the Soviet base is not on the map yet, but the enemy builds it
                if abs(x / 100 - c) < w / 2 + 1.5 and abs(y / 100 - d) < h / 2 + 1.5: top = max(top, tall)
    return top


def place_birds():
    for i, (kind, centre, up, axes, yaw, birds, why) in enumerate(FLIGHTS):
        spread, drift, band = (120.0, 110.0, 230.0) if kind != "FlockStork" else (50.0, 110.0, 150.0); best = None
        for shrink in (1.0, 0.92, 0.84, 0.76, 0.68, 0.60):
            for dx in (0, 300, -300, 600, -600):
                for dy in (0, 300, -300, 600, -600):
                    c = (centre[0] + dx, centre[1] + dy); ax = (axes[0] * shrink, axes[1] * shrink); top = clear_path(c, ax, yaw, band)
                    score = max(top + 200.0 + spread + drift, up) + 400.0 * (1 - shrink) + 0.1 * (abs(dx) + abs(dy))
                    if best is None or score < best[0]: best = (score, c, ax, max(top + 200.0 + spread + drift, up), top)
        _s, c, ax, z, top = best
        if z > (2700.0 if kind == "FlockStork" else 2300.0): P.skip(kind, "%s: would have to fly at %d cm" % (why, z)); continue
        a = P.spawn(kind, c[0], c[1], z, yaw, why=why); e, f = a.get_editor_property("Ellipse"), a.get_editor_property("FlightSettings")
        for k, v in (("semi_axis_x", ax[0]), ("semi_axis_y", ax[1]), ("clockwise", bool(i % 2))): e.set_editor_property(k, v)
        for k, v in (("bird_count", birds), ("flight_height", 0.0), ("height_spread", spread), ("height_drift_amplitude", drift), ("formation_width", band * 2), ("formation_length", (2300.0 if kind != "FlockStork" else 700.0) / (math.pi * (ax[0] + ax[1]))), ("follow_terrain", False), ("seed", 200 + i)): f.set_editor_property(k, v)
        a.set_editor_property("Ellipse", e); a.set_editor_property("FlightSettings", f)
        FLOCKS.append(dict(label=a.get_actor_label(), ellipse=[round(ax[0]), round(ax[1]), yaw], height=round(z), highest_thing_under_path=round(top)))


def place_spots():
    for kind, (x, y), up, why in SPOTS: P.spawn(kind, x, y, max(-400.0, min(P.ground(x, y) or 0.0, 600.0)) + up, why=why)


FOGPROOF = {"PAR_LIVING_Litter_": ("NS_BerlinStreetLitter_B", "NS_PAR_LIV2_StreetLitter"), "PAR_LIVING_FireBarrel_": ("NS_Paris_BarrelFire", "NS_PAR_LIV2_BarrelFire")}


def hide_under_fog(_=None):
    """The street litter and the barrel fires of the first set shone through ground the player has never seen. They get our own copies (fogproof_build.py):
    same effect, drawn under the fog of war. Only the effect asset is changed, the actors stay where they are. Asked for by the orchestrator on 25-12-2026."""
    done = P.REPORT["fogproof"] = {}
    for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        n = a.get_actor_label()
        for start, (old, new) in FOGPROOF.items():
            if not n.startswith(start): continue
            c = a.get_component_by_class(unreal.NiagaraComponent); have = c and c.get_editor_property("asset"); have = have.get_name() if have else None
            if have not in (old, new): P.REPORT["skipped"].append("fogproof FAILED: %s carries %s" % (n, have)); continue
            if have == old: a.modify(); c.modify(); c.set_asset(unreal.load_asset(NEW.rsplit("/", 1)[0] + "/" + new))
            done[n] = c.get_editor_property("asset").get_name()


def tie_to_houses(_=None):
    """Both sets: what hangs on a house that can fall sinks with it (../tie_to_houses.py, the same way for all packages)."""
    import importlib, sys
    if ROOT + "Source/Tools/ParisMap" not in sys.path: sys.path.insert(0, ROOT + "Source/Tools/ParisMap")
    import tie_to_houses as T
    P.REPORT["tied"], faults = importlib.reload(T).tie(("PARLIV_", "PARLIV2_"), ("PAR_LIVING_", "PAR_LIV2_"))
    P.REPORT["skipped"] += ["tie FAILED: " + f for f in faults]


def run(world, spawner=None):
    P.W, P.SPAWN, P.RNG = world, spawner or P.default_spawn, random.Random(2045); P.REPORT = {"counts": {}, "skipped": [], "placed": []}
    P.CLASSES.clear(); P.PLACED.clear(); KEEP.clear(); FLOCKS.clear(); TAKEN.clear(); P.REPORT["removed"] = P.clear(); load_grid(); P.collect_obstacles()
    try: LAST[:] = json.load(open(SAVED + "placed2.json"))["placed"]
    except OSError: LAST.clear()
    for k in OLD_KINDS: P.CLASSES[k] = unreal.EditorAssetLibrary.load_blueprint_class(OLD + k)
    layout = json.load(open(P.LAYOUT, encoding="utf-8")); FIRES[:] = list(MORE_FIRES)
    for a in P.actors_sub().get_all_level_actors():
        n = a.get_actor_label()
        if n.startswith("PAR_ATMO_") and "Fog" not in n: q = a.get_actor_location(); FIRES.append((q.x, q.y, 500.0 if n[9:].startswith(("Smoke", "Column")) else 350.0))
    for step, args in ((place_ground, (layout,)), (place_walls, ()), (place_tarps, ()), (place_tower_iron, ()), (place_birds, ()), (place_spots, ()), (hide_under_fog, ()), (tie_to_houses, ())):
        try: step(*args)
        except Exception as error:      # noqa: BLE001
            import traceback
            P.REPORT["skipped"].append("%s FAILED: %s" % (step.__name__, traceback.format_exc())); P.log("ERROR %s: %s" % (step.__name__, error))
    by = {f["label"]: f for f in FLOCKS}
    for p in P.REPORT["placed"]: p["kind"] = p["label"][len(P.PREFIX):].rsplit("_", 1)[0]; p.update(by.get(p["label"], {}))
    inside = []
    for a in P.actors_sub().get_all_level_actors():      # both sets, birds may stay
        n = a.get_actor_label(); q = a.get_actor_location()
        if n.startswith(("PAR_LIV2_", "PAR_LIVING_")) and "Flock" not in n and in_yard(q.x, q.y, REACH.get(n.split("_", 2)[2].rsplit("_", 1)[0], 0.0)): inside.append((n, round(q.x), round(q.y)))
    print("in the building ground of the Soviet base:", inside)
    json.dump(P.REPORT, open(SAVED + "placed2.json", "w"), indent=1)
    print("placed", sum(P.REPORT["counts"].values()), P.REPORT["counts"], "removed", P.REPORT["removed"])
    print("under the fog of war", sorted(P.REPORT["fogproof"].items()))
    print("tied to houses that can fall", len(P.REPORT["tied"]))
    for s in P.REPORT["skipped"]: print("LEFT OUT", s[:1500] if "FAILED" in s else s[:170])
    return P.REPORT

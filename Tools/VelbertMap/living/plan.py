"""Where the living things of Ger_Velbert stand, and what the player sees moving. Plain arithmetic, no Unreal.

    python plan.py      -> V:/RR_Velbert/living/plan.json (read by place.py in the editor), test/plan.jpg, coverage printed

Reads the terrain (height, roads, ramps, ways), the placement lists of the other packages and the anchors of the lies. Things with a
fixed cause come first (lies, workshop, bridges, warm ground); then the views of the player's camera that show fewer than two moving
things are filled with what belongs to that ground. Coverage counts only what is pale, lit or glowing, at least 40 pixels wide and
4 pixels in motion within 4 seconds at 1920 pixels. Drifting leaves, fluff and ash are not counted. What stands in front is not known here.
"""
import array
import json
import math
import os
import random
import sys

import kinds as K

DROP = "V:/RR_Velbert/"
LAYOUT = json.load(open(DROP + "terrain/gen/Ger_Velbert_layout.json"))
INFO = json.load(open(DROP + "living/fbx/info.json"))
LAND = LAYOUT["landscape"]
CAMERA_PITCH, ARMS = 58.0, (3000.0, 5200.0)
WIDTH, MOVE_PX, SPAN_PX = 1920.0, 4.0, 40.0
NOT_COUNTED = ("DriftLeaves", "DriftFluff", "DriftAsh", "Owl", "WoodShed", "TarpPile", "Shutter", "Bats")      # too small, too dark or too slow for the arithmetic
DUST = ("DriftLeaves", "DriftFluff", "DriftAsh", "WarmSteam", "Bats", "SearchBeam", "LocatorHorns", "Generator")      # nothing solid: may lie over anything but a road
FACE_SOUTH = 0.0                 # the show side of all my meshes is -X, so yaw 0 looks at the camera
LAMP = (400.0, -21600.0)         # the film's opening lamp stands alone in a dark field


# ---- ground -------------------------------------------------------------------------------------------------------------
def _heights():
    with open(LAYOUT["files"]["height"], "rb") as f:
        return array.array("H", f.read())


HEIGHTS = _heights()


def ground(x, y):
    n, q = LAND["verts_x"], LAND["quad_cm"]
    fx, fy = min(max((x - LAND["corner"][0]) / q, 0), n - 1.001), min(max((y - LAND["corner"][1]) / q, 0), LAND["verts_y"] - 1.001)
    i, j = int(fx), int(fy)
    a, b = fx - i, fy - j

    def h(u, v):
        return (HEIGHTS[v * n + u] - 32768.0) * 100.0 / 128.0
    return h(i, j) * (1 - a) * (1 - b) + h(i + 1, j) * a * (1 - b) + h(i, j + 1) * (1 - a) * b + h(i + 1, j + 1) * a * b


def tilt(x, y, r):
    z = [ground(x + dx, y + dy) for dx, dy in ((r, 0), (-r, 0), (0, r), (0, -r), (0, 0))]
    return max(z) - min(z)


def inside(polygon, x, y):
    hit = False
    for (x0, y0), (x1, y1) in zip(polygon, polygon[1:] + polygon[:1]):
        if (y0 > y) != (y1 > y) and x < (x1 - x0) * (y - y0) / (y1 - y0) + x0:
            hit = not hit
    return hit


REGION = {r["id"]: r["raw"].get("polygon") for r in LAYOUT["regions"] if r["raw"].get("polygon")}


# ---- what is taken ---------------------------------------------------------------------------------------------------------
def read(path, default):
    if not os.path.exists(DROP + path):
        return default
    with open(DROP + path, encoding="utf-8-sig") as f:
        return json.load(f)


class Grid:
    """Points with a radius; asks quickly what is near."""
    STEP = 1000.0

    def __init__(self):
        self.cells = {}

    def add(self, x, y, r, what):
        for i in range(int((x - r - 900) // self.STEP), int((x + r + 900) // self.STEP) + 1):
            for j in range(int((y - r - 900) // self.STEP), int((y + r + 900) // self.STEP) + 1):
                self.cells.setdefault((i, j), []).append((x, y, r, what))

    def line(self, points, r, what, step=250.0):
        for (x0, y0), (x1, y1) in zip(points[:-1], points[1:]):
            n = max(1, int(math.hypot(x1 - x0, y1 - y0) / step))
            for k in range(n + 1):
                self.add(x0 + (x1 - x0) * k / n, y0 + (y1 - y0) * k / n, r, what)

    def hit(self, x, y, r):
        for (cx, cy, cr, what) in self.cells.get((int(x // self.STEP), int(y // self.STEP)), ()):
            if (cx - x) ** 2 + (cy - y) ** 2 < (cr + r) ** 2:
                return what
        return None


def box(grid, x, y, hx, hy, yaw, what):
    """A rectangle as rows of circles."""
    a, small = math.radians(yaw), max(min(hx, hy), 60.0)
    long_, along = max(hx, hy), a if hx >= hy else a + math.pi / 2
    n = max(0, int(math.ceil((long_ - small) / small)))
    for k in range(-n, n + 1):
        d = (long_ - small) * (k / n if n else 0)
        grid.add(x + math.cos(along) * d, y + math.sin(along) * d, small * 1.2, what)


ROAD, SOLID, FREE = Grid(), Grid(), Grid()          # roads and lanes; things that stand; ground the mission or a unit needs
RADIUS = dict(Pole=80, Wires=0, Slate=950, Inn=1000, Frame=900, Kotten=950, Farm=1200, Barn=1000, CartShed=450, Trafo=200, Mast=500, DryWall=350, StoneWall=350, FencePicket=350, FenceRail=350, FenceWattle=300)


def yard():
    """The workshop's own lists: vehicles under repair, their drives to the column and out, heaps, the siding."""
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/workshop")       # first: their layout imports their plan.py, not this file
    import workshop_layout as W
    sys.path.pop(0)
    for name, (_mesh, (x, y, yaw), _up, _spot, _side, _in, _out) in W.VEHICLES.items():
        box(SOLID, x, y, 400, 190, yaw, name)
    box(SOLID, *W.STAYS[2][:2], 400, 190, W.STAYS[2][2], "unfinished hull")
    for name, drive in W.drives().items():
        for part in ("to_column", "out"):
            ROAD.line([q[:2] for q in drive[part]], 210, "drive of " + name)
    for name, x, y, _yaw in W.YARD_PROPS + W.KIT_PROPS:
        SOLID.add(x, y, 60 if "/" in name else 210, "yard " + name.split("/")[-1])
    ROAD.line([q[:2] for q in read("workshop/rail_lines.json", {"siding": [(0, 0), (0, 0)]})["siding"]], 200, "siding")


def fill_grids():
    for p in LAYOUT["paths"]:
        if p["id"].startswith("ring"):
            ROAD.line([tuple(q) for q in p["points"]], 230, "ring track")
        elif not p["id"].startswith("flight"):
            ROAD.line([tuple(q) for q in p["points"]], p["width"] / 2 + 130, p["id"])
    for way in LAYOUT["ways"]:
        ROAD.line([tuple(q[:2]) for q in way], 330, "way of the troops")
    for f in LAYOUT["features"]:
        raw = f["raw"] if "raw" in f else f["points"]["raw"]
        if raw.get("ends"):
            ROAD.line([tuple(e) for e in raw["ends"]], raw["width"] / 2 + 260, "bridge or ramp " + raw["id"])
        elif raw["kind"] == "resource":
            FREE.add(*raw["at"], 1750, "resource field")
        elif raw["kind"] == "enemy_spawn":
            FREE.add(*raw["at"], 1200, "spawn")
        elif raw["kind"] == "enemy_group":
            FREE.add(*raw["at"], 650, "garrison")
        elif raw["id"] in ("fob", "exit", "ambush"):
            FREE.add(*raw["at"], 1100, raw["id"])
    FREE.add(-21000, -29600, 3000, "the player's base")
    FREE.add(-20600, 29200, 750, "observation post")
    FREE.add(-7800, -5600, 850, "control bunker")
    for x, y, r in read("heath/keep_free.json", []):
        FREE.add(x, y, r, "free for Purple Death")
    for name, place in read("guns/pads.json", {"places": {}})["places"].items():
        FREE.add(place["actor_at"][0], place["actor_at"][1], 2300, name)
    pieces = read("heath/kit.json", {"pieces": {}})["pieces"]                                # rock faces, heaps, blocks: the placed list with the real size of each piece
    for a in read("heath/placement.json", {"actors": []})["actors"]:
        name = a["class"].split("/")[-1].split(".")[0]
        kit = pieces.get(name.replace("BP_", "SM_", 1))
        scale = a.get("scale", 1)
        sx, sy = (scale[0], scale[1]) if isinstance(scale, list) else (scale, scale)
        if not kit:
            SOLID.add(a["at"][0], a["at"][1], 170, "heath")
            continue
        lo, hi = kit["min"], kit["max"]
        x, y = step(a["at"], a["yaw"], sx * (lo[0] + hi[0]) / 2, sy * (lo[1] + hi[1]) / 2)
        box(SOLID, x, y, sx * (hi[0] - lo[0]) / 2, sy * (hi[1] - lo[1]) / 2, a["yaw"], "rock face" if "Wall" in name else "rock")
    boxes = read("guns/kit.json", {"meshes": {}})["meshes"]
    for a in read("guns/placement.json", {"actors": []})["actors"]:
        name = a["class"].split("/")[-1].split(".")[0].replace("BP_VEL_GUN_", "").replace("BP_VEL_", "")
        if name.startswith(("WireSpan", "CableDuct", "GunPlace", "ControlBunker", "ObservationPost")):
            continue                                                                         # in the air, flat, or in FREE already
        lo, hi = boxes[name]["bounds"] if name in boxes else ([-150, -150, 0], [150, 150, 0])
        x, y = step(a["at"], a["yaw"], (lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2)
        box(SOLID, x, y, (hi[0] - lo[0]) / 2, (hi[1] - lo[1]) / 2, a["yaw"], "guns " + name)
    for r in LAYOUT["regions"]:
        if r["id"].startswith(("hall", "drum", "chimney", "bunker", "tower", "boulder", "ruin")) and r["raw"].get("polygon"):
            p = r["raw"]["polygon"]
            x, y = sum(q[0] for q in p) / len(p), sum(q[1] for q in p) / len(p)
            box(SOLID, x, y, r["raw"]["len_m"] * 50, r["raw"]["wid_m"] * 50, r["raw"]["yaw_m"], r["id"])
    yard()
    dress = read("terrain/gen/dress.json", {"stones": [], "growth": []})
    for s in dress["stones"]:
        if s[0].startswith(("Block", "StoneHeap", "GuardStone")):
            SOLID.add(s[1], s[2], 130, "stone")
    for s in dress["growth"]:
        if s[0].startswith("Blackthorn"):
            SOLID.add(s[1], s[2], 110, "thorn")
    for package in ("village", "workshop", "bridges", "death"):
        for a in read(package + "/placement.json", {"actors": []})["actors"]:
            name = a["class"].split("/")[-1].split(".")[0].replace("BP_VEL_", "")
            if package == "bridges":
                continue                                            # the ramps and bridges are in the roads already
            if a.get("size"):
                box(SOLID, a["at"][0], a["at"][1], a["size"][0] / 2, a["size"][1] / 2, a["yaw"], name)
            else:
                SOLID.add(a["at"][0], a["at"][1], next((r for k, r in RADIUS.items() if name.startswith(k)), 180), name)
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/decoy")
    import decoy_layout as D
    for lie in (1, 2, 3):
        for n in (1, 2, 3, 4):
            p = D.plot(lie, n)
            box(SOLID, p["at"][0], p["at"][1], p["size_ns"] / 2 + 40, p["size_ew"] / 2 + 40, 0, "dummy %d %d" % (lie, n))
    anchors = read("decoy/anchors.json", {"lies": {}, "dummies": {}})
    for lie in anchors["lies"].values():
        for s in lie["stack_tops"]:
            SOLID.add(s["at"][0], s["at"][1], 200, "chimney")
        for t in lie["tar_pots"]:
            SOLID.add(t["at"][0], t["at"][1], 190, "tar pot")
    return anchors


# ---- views ----------------------------------------------------------------------------------------------------------------
class Views:
    """The player's camera over a raster of the map, looking north."""
    STEP = 2000

    def __init__(self, arm):
        c, s = math.cos(math.radians(CAMERA_PITCH)), math.sin(math.radians(CAMERA_PITCH))
        self.c, self.s, self.arm = c, s, arm
        self.at = {(x, y): (x - arm * c, y, ground(x, y) + arm * s) for x in range(-28000, 28001, self.STEP) for y in range(-36000, 36001, self.STEP)}
        self.seen = {k: [] for k in self.at}

    def depth(self, key, q):
        """Depth (cm) of a point inside the picture, else None."""
        cx, cy, cz = self.at[key]
        dx, dy, dz = q[0] - cx, q[1] - cy, q[2] - cz
        d = dx * self.c - dz * self.s
        if d <= 100:
            return None
        return d if abs(dy / d) < 0.95 and abs((dx * self.s + dz * self.c) / d) * 16 / 9 < 0.92 else None

    def near(self, q):
        reach = self.arm * 1.9
        for i in range(int(math.ceil((q[0] - reach + 28000) / self.STEP)), int((q[0] + reach + 28000) // self.STEP) + 1):
            for j in range(int(math.ceil((q[1] - reach + 36000) / self.STEP)), int((q[1] + reach + 36000) // self.STEP) + 1):
                k = (-28000 + i * self.STEP, -36000 + j * self.STEP)
                if k in self.at:
                    yield k

    def shows(self, name, q):
        """The views in which this kind visibly moves."""
        if name in NOT_COUNTED:
            return []
        travel, out = K.KINDS[name]["travel"] if name != "Train" else 1300, []
        size = INFO.get(name if name != "Train" else "TrainEngine")
        span = math.hypot(size["size"][1], size["size"][2]) if size else 800.0
        for k in self.near(q):
            d = self.depth(k, q)
            if d and travel / d * WIDTH / 2 >= MOVE_PX and span / d * WIDTH / 2 >= SPAN_PX:
                out.append(k)
        return out


class Plan:
    def __init__(self):
        self.items, self.left_out, self.count = [], [], {}
        self.rng = random.Random(1945)
        self.views = [Views(a) for a in ARMS]
        self.own = Grid()

    def put(self, name, x, y, z, yaw, tag=None, state="any", **more):
        self.count[name] = self.count.get(name, 0) + 1
        item = dict(kind=name, label="VEL_LIV_%s_%02d" % (name, self.count[name]), at=[round(x, 1), round(y, 1), None if z is None else round(z, 1)], yaw=round(yaw, 1), tag=tag, **more)
        self.items.append(item)
        if name not in DUST:
            self.own.add(x, y, self.radius(name), item["label"])
        q = (x, y, (ground(x, y) if z is None else z) + 100)
        for v in self.views:
            for k in v.shows(name, q):
                v.seen[k].append(item["label"])
        return item

    @staticmethod
    def radius(name):
        if name in DUST or name not in INFO:
            return 100.0
        s = INFO[name]["size"]
        return max(70.0, 0.5 * max(s[0], s[1]) * 0.85)

    def why_not(self, name, x, y, margin=40.0, may=()):
        """The reason why this place is not free, or None."""
        if abs(x) > 29600 or abs(y) > 37100:
            return "edge"
        r = self.radius(name) + margin
        if name in DUST:
            return None
        for grid in (ROAD, SOLID, FREE, self.own):
            what = grid.hit(x, y, r)
            if what and what not in may:
                return what
        if math.hypot(x - LAMP[0], y - LAMP[1]) < 2600:
            return "the opening lamp stands alone"
        return "slope" if tilt(x, y, min(r, 200)) > (90 if name in ("FoilSnag", "EmberStump") else 45) else None

    def near(self, name, x, y, reach, yaw=FACE_SOUTH, tag=None, tries=70, least=0.0, may=(), turn=14.0, **more):
        """The first free place round a point, from near to far."""
        why = None
        for k in range(tries):
            a, d = self.rng.uniform(0, 2 * math.pi), least + (reach - least) * (k + self.rng.random()) / tries
            px, py = x + d * math.cos(a), y + d * math.sin(a)
            why = self.why_not(name, px, py, may=may)
            if why is None:
                return self.put(name, px, py, None, yaw + self.rng.uniform(-turn, turn), tag, **more)
        self.left_out.append("%s near %d,%d: %s" % (name, x, y, why))
        return None


# ---- things with a fixed cause ----------------------------------------------------------------------------------------------
def outward(yaw):
    """Actor yaw of a thing that hangs on a wall whose outward normal is `yaw`: its show side is -X."""
    return (yaw + 180.0 + 180.0) % 360.0 - 180.0


def step(at, yaw, d, side=0.0):
    a = math.radians(yaw)
    return at[0] + d * math.cos(a) - side * math.sin(a), at[1] + d * math.sin(a) + side * math.cos(a)


def lies(plan, anchors):
    ring = read("decoy/ring_track.json", None)["lies"]
    derail = {"1": (-2860, -5690), "2": (1740, 16310), "3": (9030, 36060)}
    for n, lie in ring.items():
        points, length = lie["points"], lie["length_cm"]
        spot = min(points, key=lambda p: math.hypot(p["x"] - derail[n][0], p["y"] - derail[n][1]))
        plan.put("Train", lie["centre"][0], lie["centre"][1], None, 0, None, dz=24.0, own_tag="VEL_Train_" + n, ring=[[p["x"] - lie["centre"][0], p["y"] - lie["centre"][1]] for p in points], start=round(0.519 * length), derail=round(spot["s"]))
        for v in plan.views:                                                            # it goes round: everywhere on the ring
            for p in points[::6]:
                for k in v.shows("Train", (p["x"], p["y"], 1000)):
                    if "Train_" + n not in v.seen[k]:
                        v.seen[k].append("Train_" + n)
    for tag, dummy in sorted(anchors["dummies"].items()):
        lie = tag.split("_")[2]
        for i, s in enumerate(dummy["strips"]):                                         # torn felt: all that the player can see, few on the other sides
            front = abs(s["yaw"]) > 100
            if not front and i % 2:
                continue
            x, y = step(s["at"], s["yaw"], 9)
            hall = dummy["kind"] != "gasometer"
            plan.put("FeltFlap", x, y, s["at"][2] + (125 if hall else 0), outward(s["yaw"]), tag, wall=True)
        windows = dummy["glow_windows"]
        gates = [w for w in windows if w["kind"] in ("furnace", "gate") and abs(w["yaw"]) > 100]
        if gates:
            w = gates[0]
            x, y = step(w["at"], w["yaw"], 190)
            plan.put("FurnaceDrum", x, y, None, outward(w["yaw"]), tag)
        arches = [w for w in windows if w["kind"] == "arch" and abs(w["yaw"]) > 100]
        if arches:
            w = arches[-1]
            x, y = step(w["at"], w["yaw"], 260, 60)
            if ROAD.hit(x, y, 100) is None:
                plan.put("WeldArc", x, y, None, outward(w["yaw"]), tag)
    for n, lie in sorted(anchors["lies"].items()):
        walls = {}
        for t in lie["tar_pots"]:
            walls.setdefault((round(t["wall_at"][0]), round(t["wall_at"][1])), t)
        for t in walls.values():                                                       # fires that lick up a wall while the lie is lit
            x, y = step(t["wall_at"], t["wall_yaw"], 95)
            if ROAD.hit(x, y, 90) is None:
                plan.put("TarFire", x, y, None, outward(t["wall_yaw"]), t["near_wall_of"])
        cx, cy = lie["at"][:2]
        scale = 0.8 if n.endswith("3") else 1.0
        for dx, dy in ((-2500, -1500), (-1300, 1900), (900, -2300), (2100, 2700), (-3000, 1800)):
            plan.near("SwingLamp", cx + dx * scale, cy + dy * scale, 1300, 0, n)
        for dx, dy in ((-2700, 300), (300, 200)):
            plan.near("SparkStack", cx + dx * scale, cy + dy * scale, 1500, 0, n)
        for dx, dy in ((-3300, -2600), (-3300, 3200), (3700, -4200)):
            plan.near("CanvasWall", cx + dx * scale, cy + dy * scale, 1700, 0, n, turn=20)
        for dx, dy in ((-500, -5000), (600, 4300)):
            plan.near("TarpPile", cx + dx * scale, cy + dy * scale, 1800, 90)
        for dx, dy in ((-4700, -3000), (4600, 2500), (-4300, 5200)):
            plan.near("FlareChute", cx + dx * scale, cy + dy * scale, 1700, 0)
        plan.put("DriftAsh", cx - 1500, cy - 900, None, 0)


def workshop(plan):
    parts = read("workshop/moving_parts.json", None)
    spots, mill, yard = parts["free_spots"], parts["states"]["actor_tag"], parts["yard_tag"]
    plan.put("MillWheel", *parts["wheel"]["axle"], 0, mill, over_ground=True)
    plan.put("TripHammer", *parts["trip_hammer"]["pivot"], 0, mill, over_ground=True)
    plan.put("Forge", *spots["forge"][:2], None, 0, mill)
    plan.put("ChainHoist", *spots["yard_hoist"][:2], None, 0, yard)
    plan.put("TestEngine", *spots["test_engine"][:2], None, 0, "VEL_Mill_2")
    plan.near("Grindstone", -6300, -25900, 900, 0, mill)
    for x, y in ((-6700, -34900), (-6500, -30400), (-6500, -27300), (-6300, -23600), (-8300, -32300)):
        plan.near("DeadLamp", x, y, 900)
    for x, y, tag in ((-6300, -32300, "VEL_Mill_1"), (-6200, -26500, "VEL_Mill_3")):         # the two lamps the works allow themselves
        plan.near("SwingLamp", x, y, 900, 0, tag)
    for x, y in ((-7200, -34300), (-7100, -29400), (-7900, -25400)):
        plan.near("TarpPile", x, y, 1100, 90)
    plan.near("WoodShed", -7300, -36200, 1300)


def machines(plan):
    """The moving parts of `guns`: my copies turn, place.py hides their still ones."""
    parts = read("guns/moving.json", {})
    for m in parts.get("searchlights", []):
        plan.put("SearchBeam", m["at"][0], m["at"][1], ground(*m["at"][:2]) + m["turn"]["at_cm"][2] + m["head"]["above_yoke_cm"][2], m["yaw"], None, on_tag=m["tag"], up=m["turn"]["at_cm"][2] + m["head"]["above_yoke_cm"][2],
                 hides=[m["turn"]["component"], m["head"]["component"]])
    for m in parts.get("locators", []):
        plan.put("LocatorHorns", m["at"][0], m["at"][1], ground(*m["at"][:2]) + m["turn"]["at_cm"][2], m["yaw"], None, on_tag=m["tag"], up=m["turn"]["at_cm"][2], hides=[m["turn"]["component"]])
    for m in parts.get("generators", []):
        x, y = step(m["at"], m["yaw"], m["exhaust_cm"][0], m["exhaust_cm"][1])
        plan.put("Generator", x, y, ground(*m["at"][:2]) + m["exhaust_cm"][2], 0, None, on_label=m["label"], up=m["exhaust_cm"][2], beside=m["exhaust_cm"][:2])


BRIDGES = {"hb1": (-14600, -500), "hb2": (-7400, 21200), "nb1": (21700, -1100), "nb2": (23000, 22400), "f1": (3700, 900), "f2": (6700, 21800)}


def night(plan):
    for name, (x, y) in BRIDGES.items():                                                 # bats hunt over the ravine beside the bridge, on the camera's side
        side = -1250 if name in ("hb1", "nb1", "nb2", "hb2") else -900
        plan.put("Bats", x + side, y, 210, 0)
    for x, y in ((-25200, -19000), (-25000, 8600), (17600, -12000)):                      # warm ground
        for k in range(3):
            a = 2.1 * k + 0.6
            plan.put("WarmSteam", x + 950 * math.cos(a), y + 950 * math.sin(a), None, 0)
    for x, y in ((-18600, 15500), (-27000, 22000), (12200, 6300), (-9000, 33000), (26500, -28500), (-28200, -9500)):
        plan.near("Owl", x, y, 1500, 0)
    for x, y in ((-10900, -33000), (-12600, -20800), (-19000, -11900), (-2300, 24500), (-7100, 26000), (16000, 15800), (-5200, 29800)):
        plan.near("DeadLamp", x, y, 1100)
    for x, y in ((-9000, -36300), (-11300, -15700), (-22300, -9800), (-4300, 28600), (17600, 18600)):
        plan.near("WoodShed", x, y, 1500)
    for house in read("village/placement.json", {"actors": []})["actors"]:                # two shutters per old house; place.py finds the wall
        name = house["class"].split("/")[-1].split(".")[0].replace("BP_VEL_", "")
        if name.startswith(("Slate", "Inn", "Frame", "Kotten", "Farm")):
            for k, side in enumerate((-230, 210)):
                plan.items.append(dict(kind="Shutter", label="VEL_LIV_Shutter_%s_%d" % (name, k + 1), at=[house["at"][0], house["at"][1] + side, None], yaw=0, tag=None, on_house=house["label"], height=(170, 190)[k]))
    for path, start, end in (("north_road", 0.06, 0.97), ("high_road", 0.44, 0.62)):      # torn telegraph line where the village's whole one does not run
        points = next(p["points"] for p in LAYOUT["paths"] if p["id"] == path)
        runs = [math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(points[:-1], points[1:])]
        total, way = sum(runs), 0.0
        marks = [total * start + k * 3300 for k in range(int(total * (end - start) / 3300) + 1)]
        for (x0, y0), (x1, y1), run in zip(points[:-1], points[1:], runs):
            for m in [m for m in marks if way <= m < way + run]:
                t, h = (m - way) / run, math.atan2(y1 - y0, x1 - x0)
                plan.near("TelegraphPole", x0 + (x1 - x0) * t - math.sin(h) * 900, y0 + (y1 - y0) * t + math.cos(h) * 900, 420, math.degrees(h) - 90, turn=5)
            way += run
    rng = random.Random(7)
    for _ in range(400):                                                                 # the burnt wood
        x, y = rng.uniform(3300, 20000), rng.uniform(-37000, -17500)
        if any(inside(REGION[k], x, y) for k in ("wall", "spur")) and plan.count.get("EmberStump", 0) < 34 and min([math.hypot(x - i["at"][0], y - i["at"][1]) for i in plan.items if i["kind"] == "EmberStump"] or [1e9]) > 1900 \
                and plan.why_not("EmberStump", x, y) is None:
            plan.put("EmberStump", x, y, None, rng.uniform(-40, 40))
    for x, y in ((7000, -31000), (12000, -27000), (16500, -31500), (12000, -34500), (6000, -21500), (8500, -26000)):
        plan.put("DriftAsh", x, y, None, 0)


# ---- filling the empty views -------------------------------------------------------------------------------------------------
FIELDS = ("field", "field_2", "field_3")
# at most so many, distance to the next of its kind, liking
FILL = {"BirdScarer": (34, 2400, 1.35), "FieldGate": (18, 3800, 1.2), "FlareChute": (46, 4200, 1.2), "FoilSnag": (260, 1500, 1.0), "EmberStump": (46, 1700, 1.3)}


def first_view(plan):
    """What the player sees first, outside the 30 m that stay free for the base: a flare parachute on the left, foil on the right, away from the stove cart of `village`."""
    x, y = -21000, -29600
    plan.near("FlareChute", x + 2050, y - 2650, 350)
    plan.near("FoilSnag", x + 1350, y - 3050, 160)
    plan.near("FoilSnag", x + 2350, y + 2050, 160)


def suits(name, x, y):
    field = any(inside(REGION[k], x, y) for k in FIELDS)
    burnt = any(inside(REGION[k], x, y) for k in ("wall", "spur", "spur_2"))
    if name == "BirdScarer":
        return field
    if name == "FieldGate":                                                              # at the edge of a field
        return field and not all(any(inside(REGION[k], x + dx, y + dy) for k in FIELDS) for dx, dy in ((700, 0), (-700, 0), (0, 700), (0, -700)))
    if name == "EmberStump":
        return burnt
    return not field if name == "FlareChute" else True


def fill(plan, want=2):
    """Greedy: the emptiest view of the usual zoom gets the thing that helps most empty views."""
    usual, given_up = plan.views[0], set()
    order = {k: plan.rng.random() for k in usual.seen}
    while True:
        empty = [k for k, seen in usual.seen.items() if len(seen) < want and k not in given_up]
        if not empty:
            return
        key = min(empty, key=lambda k: (len(usual.seen[k]), order[k]))
        best = None
        for _ in range(60):
            x, y = key[0] + plan.rng.uniform(-900, 1500), key[1] + plan.rng.uniform(-2300, 2300)
            for name, (most, gap, liking) in FILL.items():
                if plan.count.get(name, 0) >= most or not suits(name, x, y) or plan.why_not(name, x, y):
                    continue
                if any(i["kind"] == name and math.hypot(i["at"][0] - x, i["at"][1] - y) < gap for i in plan.items):
                    continue
                views = usual.shows(name, (x, y, ground(x, y) + 100))
                gain = liking * sum((want - len(usual.seen[k])) for k in views if len(usual.seen[k]) < want)
                if gain > 0 and key in views and (best is None or gain > best[0]):
                    best = (gain, name, x, y)
        if best is None:
            given_up.add(key)
            continue
        plan.put(best[1], best[2], best[3], None, plan.rng.uniform(-25, 25) if best[1] != "FlareChute" else plan.rng.uniform(-12, 12))


def drifts(plan):
    rng, spots = random.Random(11), []
    for _ in range(4000):
        x, y = rng.uniform(-28500, 28500), rng.uniform(-36000, 36000)
        if len(spots) >= 90 or min([math.hypot(x - a, y - b) for a, b in spots] or [1e9]) < 5200 or tilt(x, y, 700) > 110 or math.hypot(x - LAMP[0], y - LAMP[1]) < 2600 or SOLID.hit(x, y, 600):
            continue
        spots.append((x, y))
        wood = any(inside(REGION[k], x, y) for k in ("wall", "spur", "spur_2"))
        plan.put("DriftAsh" if wood else rng.choice(("DriftLeaves", "DriftFluff")), x, y, None, rng.uniform(-12, 12))


# ---- report ------------------------------------------------------------------------------------------------------------------
def report(plan):
    out = {}
    for v in plan.views:
        n = sorted(len(s) for s in v.seen.values())
        out["%d m" % (v.arm / 100)] = dict(views=len(n), at_least_1=round(100 * sum(1 for k in n if k >= 1) / len(n), 1), at_least_2=round(100 * sum(1 for k in n if k >= 2) / len(n), 1), median=n[len(n) // 2], most=n[-1],
                                           thin=["%d,%d" % k for k, s in v.seen.items() if len(s) < 2][:60])
    places = {"lie 1": (-400, -10800), "lie 2": (4200, 11200), "lie 3": (11000, 32000), "workshop": (-6000, -30000)}
    for name, (x, y) in places.items():
        v = plan.views[0]
        near = [len(v.seen[k]) for k in v.seen if math.hypot(k[0] - x, k[1] - y) < 3500]
        out[name] = "%d-%d moving things per view at 30 m" % (min(near), max(near))
    return out


COLOURS = dict(FoilSnag=(150, 200, 255), FlareChute=(255, 255, 255), BirdScarer=(240, 200, 90), FieldGate=(200, 140, 60), EmberStump=(255, 90, 30), TelegraphPole=(120, 255, 160), FeltFlap=(170, 170, 170), WarmSteam=(120, 160, 255))


def picture(plan):
    from PIL import Image, ImageDraw
    s = 40.0
    im = Image.new("RGB", (int(75000 / s), int(60000 / s)), (34, 38, 40))
    d, pos = ImageDraw.Draw(im), lambda x, y: ((y + 37500) / s, (30000 - x) / s)
    for r in REGION.values():
        d.polygon([pos(*p) for p in r], outline=(80, 84, 86))
    for p in LAYOUT["paths"]:
        if not p["id"].startswith("flight"):
            d.line([pos(*q) for q in p["points"]], fill=(96, 86, 70), width=5)
    for k, seen in plan.views[0].seen.items():
        if len(seen) < 2:
            x, y = pos(*k)
            d.rectangle([x - 9, y - 9, x + 9, y + 9], outline=(200, 40, 60))
    for i in plan.items:
        x, y = pos(*i["at"][:2])
        r = 3 if i["kind"].startswith("Drift") else 6
        d.ellipse([x - r, y - r, x + r, y + r], fill=COLOURS.get(i["kind"], (255, 160, 60)))
    im.save(DROP + "living/test/plan.jpg", quality=88)


def make():
    plan = Plan()
    anchors = fill_grids()
    lies(plan, anchors)
    workshop(plan)
    night(plan)
    machines(plan)
    before = report(plan)
    first_view(plan)
    fill(plan)
    drifts(plan)
    after = report(plan)
    for i in plan.items:                                                                  # fixed things: say what they stand in, a person decides
        if i["kind"] in ("ChainHoist", "TestEngine", "TarFire", "FurnaceDrum", "WeldArc") and i["at"][2] is None:
            what = {g.hit(i["at"][0], i["at"][1], 60) for g in (ROAD, SOLID)} - {None}
            if what:
                print("LOOK", i["label"], i["at"][:2], what)
    json.dump(dict(items=plan.items, left_out=plan.left_out, coverage=after), open(DROP + "living/plan.json", "w"), indent=1)
    picture(plan)
    return plan, before, after


if __name__ == "__main__":
    the_plan, first, last = make()
    print("things", len(the_plan.items), dict(sorted(the_plan.count.items())))
    print("left out", len(the_plan.left_out), the_plan.left_out[:30])
    print("with cause only", {k: (v if isinstance(v, str) else {a: b for a, b in v.items() if a != "thin"}) for k, v in first.items()})
    print("filled", {k: (v if isinstance(v, str) else {a: b for a, b in v.items() if a != "thin"}) for k, v in last.items()})
    print("thin", last["30 m"]["thin"])

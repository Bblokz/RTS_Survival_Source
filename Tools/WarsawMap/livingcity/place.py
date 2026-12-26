"""Puts the living city and its smoke, fires, birds and sounds on Ger_Warschau. warsaw_placement_import.py calls run(world) through
Saved/Warsaw/livingcity/place.py. Rerunnable: it first removes WAR_LCT_ and WAR_ATM_ actors and its own host tags. Same seed, same city.

Places are wishes; the script finds the nearest free ground, the wall tops of the real houses and the walls that stand the right way apart.
What finds no place is left out and named in Saved/Warsaw/livingcity/placed.json. placed_map.json is the same, only from the real map: with
FROZEN = True in Saved/Warsaw/livingcity/place.py those positions are used again and nothing is searched."""
import collections
import json
import math
import random
import sys

ROOT = "D:/UE5Projects/RTS_Survival/"
if ROOT + "Source/Tools/WarsawMap/livingcity" not in sys.path: sys.path.insert(0, ROOT + "Source/Tools/WarsawMap/livingcity")
import sites      # noqa: E402

SAVED = ROOT + "Saved/Warsaw/livingcity/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity/"
LIVING, SMOKE, KEY, SEED = "WAR_LCT_", "WAR_ATM_", "WARATM_", 1976
# centre, half sizes, the layout's group there.  Free spots and the tags come from the pockets team (Saved/Warsaw/pockets/notes.md).
YARDS = {"OldTown": ((7300, -12600), 2300, 2200, "pocket_oldtown"), "Brewery": ((-13500, -27500), 2500, 2500, "pocket_brewery"), "Power": ((-10800, -2200), 2500, 1900, "pocket_power")}
PARTS_TAG = {k: "WAR_Parts_" + k for k in YARDS}

# label, Blueprint, wish, free radius (cm), yaw, extra.  yard: changes with that pocket.
GROUND = [
    ("Bell_OldTown", "FoodBell", (6750, -14470), 110, 80, dict(yard="OldTown")), ("Bell_Brewery", "FoodBell", (-14480, -27950), 110, 80, dict(yard="Brewery")), ("Bell_Power", "FoodBell", (-10300, -3000), 110, 80, dict(yard="Power")),
    ("Engine", "Flywheel", (-9870, -3780), 250, 90, dict(yard="Power")), ("Valve_1", "SteamValve", (-12300, -3400), 170, 90, dict(yard="Power")), ("Valve_2", "SteamValve", (-7200, -3700), 200, 60, dict(yard="Power")),
    ("Kitchen_Praga", "SoupKitchen", (-1500, 24600), 420, 80, {}),
    ("Washing_1", "WashingYard", (-15500, -20500), 460, 75, {}), ("Washing_2", "WashingYard", (-28500, -28500), 460, 70, {}), ("Washing_3", "WashingYard", (3500, -34200), 460, 80, {}), ("Washing_4", "WashingYard", (-7500, 24500), 460, 75, {}), ("Washing_5", "WashingYard", (8800, -8300), 460, 75, {}),
    ("Curtain", "TheatreCurtain", (6300, -18600), 420, 62, dict(high=700)), ("StreetClock", "StreetClock", (-9800, -13500), 130, 85, {}), ("Tram", "TrolleyArc", (-15300, -15000), 440, 85, {}), ("Piano", "WindPiano", (-7800, -17300), 230, 50, {}), ("Piano_West", "WindPiano", (-27000, -30300), 230, 75, {}),
    ("Scarecrow_1", "Scarecrow", (300, -29100), 110, 85, dict(but=("rad_saxon",))), ("Scarecrow_2", "Scarecrow", (24500, 21500), 110, 80, {}),
    ("Field_Cabbage_1", "FieldCabbage", (1400, -28600), 480, 10, dict(but=("rad_saxon",))), ("Field_Bean_1", "FieldBean", (900, -29700), 480, 12, dict(but=("rad_saxon",))), ("Field_Cabbage_2", "FieldCabbage", (-4700, -29700), 480, -8, {}),
    ("Field_Cabbage_3", "FieldCabbage", (24000, 22300), 480, 15, {}), ("Field_Bean_2", "FieldBean", (22800, 23400), 480, 15, {}),
    ("Leaves_Central", "LeafWhirl", (-17600, -26800), 300, 0, {}), ("Leaves_Castle", "LeafWhirl", (-2600, -13300), 300, 40, {})]
FAR = dict(WashingYard=5500.0, TrolleyArc=8000.0, FieldCabbage=5000.0, FieldBean=5000.0, WindPiano=4000.0)      # how far from the wish; else 26 m
NETTLES = [(-29000, -23500), (-24000, -13300), (-22500, -8000), (-12500, -34800), (-3500, -34500), (3000, -26800), (-8500, -21000), (9500, -30500), (18000, -36000), (27500, -34500), (5500, -7700), (-15800, -6000), (-25500, 27500), (-8500, 26000), (17500, 24500), (27500, 18000)]
# roosts: kind, place, birds, radius.  The film lets birds rise from the quay at each landing and shows some on the stranded steamer.
ROOSTS = [("Pigeon", (3300, -16000), 16, 650), ("Pigeon", (-10200, -12700), 12, 500), ("Gull", (10200, 350), 8, 450), ("Gull", (-3900, 2700), 8, 450), ("Gull", (-14600, 4900), 8, 450), ("Gull", (-9300, 9500), 9, 700)]
# flocks: kind, centre, half axes, clockwise.  Pigeons over the start and swifts over the Citadel: what the player sees first and last; gulls over both fords of Praga
FLOCKS = [("Swifts", (22800, -17600), (2300, 1700), True), ("Swifts", (8000, -11800), (2300, 1700), False), ("Swifts", (-14000, -26500), (2300, 1700), True), ("Pigeons", (4300, -17000), (1900, 1500), False), ("Pigeons", (2500, -29500), (1900, 1500), True), ("Pigeons", (9500, 29300), (1900, 1500), False),
          ("Gulls", (-4200, 11400), (4200, 2200), False), ("Gulls", (-16500, 12600), (4200, 2100), True)]
# per flock: birds, smallest and largest size, mesh.  Lanes, swing and heading come from the material (build.py, build_air), so the actor keeps all of them on one lane.
BIRDS = {"Pigeons": (22, 1.5, 1.8, "FlockPigeon"), "Swifts": (20, 1.7, 2.0, "FlockSwift"), "Gulls": (16, 1.4, 1.7, "FlockGull")}      # larger than life: a real pigeon is 8 pixels wide at the usual zoom
FLOCK_LOW = {"Swifts": 1500.0, "Pigeons": 1100.0}      # cm over the ground: their lowest birds; the river has nothing that high
SPOTS = [("Coo_Theatre", "Coo", (3300, -16000), 200), ("Coo_Napoleon", "Coo", (-10200, -12700), 200), ("Gulls_Steamer", "GullCall", (-9300, 9500), 300)]
KITCHEN_CHIMNEYS = [(8170, 23500), (2550, 26700), (-26500, -21500), (-3800, -20500), (-9500, 21200), (6500, 18200), (20500, 16000)]      # houses where people live: thin grey smoke

# key, size, wish.  Big: a long burning wall top; mid: shorter; small: a corner
FIRES = [("Hale", "big", (-14500, -33800)), ("NowySwiat", "mid", (-4800, -21800)), ("Marszalk", "big", (-20500, -20500)), ("Wspolna", "mid", (-27500, -19800)), ("Krolewska", "small", (-12800, -20500)), ("Swieto", "mid", (-3700, -16000)), ("Weigh", "small", (-22500, -14800)),
         ("Senat", "big", (1500, -23500)), ("West", "mid", (7500, -33500)), ("Dump", "big", (23500, -35000)), ("Kosciel", "mid", (12600, -2700)), ("Targowa", "mid", (-9000, 21000)), ("Zabkowska", "small", (-22500, 25500)), ("ZooRow", "mid", (21000, 16800))]
SIZE = {"big": dict(count=4, apart=215, grow=1.35, light=(8.0, 1050.0, (1.0, 0.36, 0.08)), column="Column_Big", plume=(1300, 1300, 420), volume=0.95, sound="FireBig"),
        "mid": dict(count=3, apart=190, grow=1.1, light=(7.0, 800.0, (1.0, 0.38, 0.09)), column="Column_Mid", plume=(1050, 950, 420), volume=0.8, sound="FireBig"),
        "small": dict(count=2, apart=170, grow=0.85, light=(6.5, 620.0, (1.0, 0.41, 0.11)), column="Column_Thin", plume=(650, 550, 280), volume=0.7, sound="FireSmall")}
MORE_FIRES, FIRES_APART = 16, 4200.0      # further house fires where the picture of the game camera has none yet; the search picks the houses
# fires in a barrel for the people of the pockets: warm light on the ground, no smoke that hides anything
BARRELS = [("OldTown_1", "OldTown", (8300, -13600)), ("OldTown_2", "OldTown", (6100, -11600)), ("Brewery_1", "Brewery", (-14300, -26900)), ("Brewery_2", "Brewery", (-12500, -28200)), ("Power_1", "Power", (-11300, -2900)), ("Power_2", "Power", (-9300, -2300)), ("Vault", None, (17400, -17200))]      # the last one: the guards of the seed vault
BARREL = "/Game/IndustrialArea/Meshes/SM_Barrel"
GAPS = 6
STUBS = ("StubRing", "_B2_Facade2St", "_E7_HalfHouse", "Shell1St", "_E2_Courtyard", "_E3_CoreRow", "BerlinFoot_CollapseHeap", "BerlinFoot_StubHeap", "BerlinFoot_Shell")      # terrain's pieces that are what is left of a burnt house
OPEN_HOUSES = tuple("WAR_POC_OT_" + k for k in ("E0", "E1", "E2", "E3", "S1"))                          # the Old Town houses without a roof
SLOPE_RUINS = ("Collapsed", "Cellars", "Arcade")                                                        # pieces of the escarpment that burnt out
STOVES = ("WAR_CIT_Barracks", "WAR_ESC_Goods_Shed_0")                                                                          # other packages' houses that people heat
HEAP = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Tenements/Cover/BP_WAR_Heap_"      # the tenements' own, only placed
SMOULDER = {"Dark": (44, 2300.0, (1500, 2300, 430)), "Heavy": (10, 3600.0, (1300, 1900, 330)), "Shell": (22, 2600.0, (1000, 1500, 150)), "Wisp": (14, 1900.0, (800, 1200, 90))}      # how many, apart, plume along / up / half width
# Smoke with a fixed place, set before the search: (kind, place, how far the burnt thing may be from it). Each one, and the three chimneys at the start and in the goods yard, is
# paid for with a wisp. The headquarters' picture shows no more than 50 m of ground to the west, 60 m stay free: only the two upper corners are left.
WISHES = [("Dark", (15600, 27000), 1500), ("Shell", (3400, 26650), 1500), ("Dark", (-20250, 27250), 1200), ("Shell", (-21700, 19500), 1500)]
PAID = len(WISHES) + 3
DARK_AT_EDGE = 2      # dark columns wanted in the outer part of every picture of the widest zoom


# ---- plan: no Unreal --------------------------------------------------------------------------------------------------
def centre(region):
    return tuple((region.get("blob") or region.get("rect"))["at"])


def behind(h):
    a = math.radians(h["yaw"]); return h["at"][0] - 250 * math.cos(a), h["at"][1] - 250 * math.sin(a)


def turned(angle): return math.cos(math.radians(angle)), math.sin(math.radians(angle)), 0.0


class Plan:
    """houses, heaps: dict(label, mesh, at, yaw, scale, height, width, m, triangles). tops: {yard: [world place of a chimney top]}."""
    def __init__(self, city, houses, heaps, tops, seed=SEED):
        self.rules, self.city, self.houses, self.heaps, self.tops, self.seed = sites.Rules(), city, houses, heaps, tops, seed
        self.out, self.hosts, self.missing = [], {}, []; city.houses = houses

    def rng(self, key): return random.Random("%d%s" % (self.seed, key))

    def add(self, label, bp, at, yaw=0.0, **more): self.out.append(dict(label=label, bp=bp, at=[round(float(v), 1) for v in at], yaw=round(float(yaw), 1), **more))

    def near_houses(self, wish, far): return [h for h in sorted(self.houses, key=lambda h: math.dist(h["at"][:2], wish)) if math.dist(h["at"][:2], wish) < far]

    def ground(self):
        for label, bp, wish, r, yaw, extra in GROUND + [("Nettles_%02d" % k, "FieldNettle", w, 300, 37 * k, {}) for k, w in enumerate(NETTLES)]:
            yard = extra.get("yard"); but = extra.get("but", ()) + ((YARDS[yard][3],) if yard else ())
            at = sites.search(self.rules, self.city, wish, r, 1500.0 if yard else FAR.get(bp, 2600.0), but, extra.get("high", 400))
            if at is None: self.missing.append(label); continue
            self.add(label, "BP_WAR_LCT_" + bp, (*at, self.city.ground(*at)), yaw, tags=[PARTS_TAG[yard]] if yard else []); self.city.taken.append((at[0], at[1], r, label))

    def chimneys(self):
        for yard, names in (("Brewery", ["ChimneyBrewery"]), ("Power", ["Chimney", "Chimney"])):
            tops = self.tops.get(yard, [])
            if len(tops) < len(names): self.missing.append("chimney tops %s: %d of %d" % (yard, len(tops), len(names)))
            for k, (bp, at) in enumerate(zip(names, tops)): self.add("Chimney_%s_%d" % (yard, k), "BP_WAR_LCT_" + bp, at, 0, tags=[PARTS_TAG[yard]])
            if yard == "Power" and tops: self.add("StackWind", "BP_WAR_LCT_StackWind", (tops[0][0], tops[0][1], self.city.ground(*tops[0][:2]) + 500), 0)
        for k, wish in enumerate(KITCHEN_CHIMNEYS):
            for h in self.near_houses(wish, 4000):
                if h["height"] < 800 or h["label"] in self.hosts: continue
                top = max((v for t in h["triangles"] for v in t), key=lambda v: v[2]); at = sites.apply(h["m"], (top[0], top[1], top[2] - 8))
                if self.rules.smoke_hides(at[0], at[1], 500, 500, 200): continue
                self.add("KitchenSmoke_%d" % k, "ATM:Chimney_Grey", at, 0, scale=[0.55] * 3, host=h["label"]); break
            else: self.missing.append("kitchen chimney %d" % k)
        for k, label in enumerate(STOVES):
            high = [sites.apply(p["m"], v) for p in self.city.parts if p["owner"] == label for t in self.city.meshes[p["mesh"]] for v in t]
            if high: at = max(high, key=lambda v: v[2]); self.add("StoveSmoke_%d" % k, "ATM:Chimney_Grey", (at[0], at[1], at[2] - 8), 0, scale=[0.6] * 3, host=label)
            else: self.missing.append("stove of " + label)

    def lines(self):
        """A line needs two walls that face each other at the right distance; it is stretched a little to fit. The cloth blows towards the camera."""
        hung = []
        for bp, length, lo, hi, up, want, wish in (("WashingLine", 848.0, 0.98, 1.25, 520, 3, None), ("ArmbandLine", 1144.0, 0.90, 1.25, 640, 4, YARDS["OldTown"][0])):
            found = []; order = self.near_houses(wish, 1e9) if wish else self.rng(bp).sample(self.houses, len(self.houses))
            for h in order[:110]:
                if wish and min(math.dist(h["at"][:2], c) for c, *_r in YARDS.values()) > 9500: continue      # the armbands belong to the people of a pocket
                if len(found) >= want: break
                for turn in (0, 180, 90, -90):
                    d = turned(h["yaw"] + turn); z = self.city.ground(*h["at"][:2]) + up
                    if abs(d[1]) > 0.8: continue                          # runs towards the camera: only its end would show
                    half = 0.5 * (h["depth"] if turn in (0, 180) else h["width"]); start = (h["at"][0] + d[0] * (half + 250), h["at"][1] + d[1] * (half + 250), z)
                    back = self.city.ray(start, (-d[0], -d[1], 0.0), 600)
                    if back is None or back[1]["owner"] != h["label"]: continue
                    wall = tuple(start[k] - d[k] * (back[0] - 2) for k in range(3)); other = self.city.ray(wall, d, length * hi)
                    if other is None or other[0] < length * lo or other[1]["owner"] == h["label"]: continue
                    c = tuple(wall[k] + d[k] * other[0] / 2 for k in range(3))
                    if any(math.dist(c, f) < 2500 for f in hung): continue
                    side = math.degrees(math.atan2(d[1], d[0])) - 90; side += 180 if turned(side)[1] < 0 else 0
                    yard = next((y for y, (p, hx, hy, _i) in YARDS.items() if abs(c[0] - p[0]) < hx + 1200 and abs(c[1] - p[1]) < hy + 1200), None)
                    if yard and bp == "WashingLine": continue             # the yards have their own
                    found.append(c); hung.append(c); self.add("%s_%d" % (bp, len(found)), "BP_WAR_LCT_" + bp, c, side, scale=[1, round(other[0] / length, 3), 1], tags=[PARTS_TAG[yard]] if yard else [], host=h["label"]); break
            if len(found) < want: self.missing.append("%s %d of %d" % (bp, len(found), want))

    def on_wall(self, h, side, up, least=0.95):
        """Place on the street wall of a house, `side` cm along it and `up` cm over the ground, or None."""
        d = turned(h["yaw"]); at = h["at"]; o = (at[0] + d[0] * 1500 - d[1] * side, at[1] + d[1] * 1500 + d[0] * side, self.city.ground(*at[:2]) + up); hit = self.city.ray(o, (-d[0], -d[1], 0.0), 1450)
        if hit is None or hit[1]["owner"] != h["label"] or abs(sites.dot(hit[2], d)) < least: return None
        return tuple(o[i] - d[i] * (hit[0] - 1) for i in range(3))

    def walls(self):
        found = []
        for h in self.near_houses((2300, -12600), 17000):
            if len(found) >= 6: break
            if turned(h["yaw"])[1] < 0.2: continue                       # its street side is hidden from the camera, which looks west
            at = self.on_wall(h, self.rng(h["label"]).choice((-1, 1)) * 0.36 * h["width"], 345)
            if at and all(math.dist(at, f) > 1600 for f in found): found.append(at); self.add("Sign_%d" % len(found), "BP_WAR_LCT_Sign" + ("Boot", "Key")[len(found) % 2], at, h["yaw"], host=h["label"])
        if len(found) < 6: self.missing.append("signs %d of 6" % len(found))
        for h in self.near_houses((-9000, 23500), 9000):                  # the sack hoist of a Praga corn dealer: needs a wall over 8 m and free ground below
            at = self.on_wall(h, 0, 760); d = turned(h["yaw"])
            if at and h["height"] > 860 and d[1] > -0.5 and self.on_wall(h, 0, 700) and not self.city.blocked(at[0] + d[0] * 150, at[1] + d[1] * 150, 70, 700): self.add("GrainHoist", "BP_WAR_LCT_GrainHoist", at, h["yaw"], host=h["label"]); break
        else: self.missing.append("grain hoist wall")

    def birds(self):
        moved = {}
        for k, (kind, wish, n, r) in enumerate(ROOSTS):
            key, wish = wish, sites.search(None, self.city, wish, 0.6 * r, 2600.0) or wish; moved[key] = wish; self.add("Roost_%s_%d" % (kind, k), "BP_WAR_LCT_Roost" + kind, (*wish, self.city.ground(*wish)), 0, roost=dict(n=n, r=r, seed=SEED + k))
        for k, (kind, c, half, clockwise) in enumerate(FLOCKS):
            c = self.free_sky(c, half, FLOCK_LOW[kind]) if kind in FLOCK_LOW else c
            self.add("Flock_%s_%d" % (kind, k), "BP_WAR_LCT_Flock" + kind, (*c, self.city.ground(*c)), 0, flock=dict(kind=kind, half=half, clockwise=clockwise, seed=SEED + 7 * k))
        for label, bp, at, up in SPOTS:
            at = moved.get(at, at); self.add(label, "BP_WAR_LCT_" + bp, (*at, self.city.ground(*at) + up), 0)
        x, y = -1600, -28300; g = self.city.ground(x, y)                   # dead leaves turn in the dry basin of the Saxon Garden's fountain
        basin = sorted(q[2] for p in self.city.near(x - 330, y - 330, x + 330, y + 330) for q in self.city.points(p) if 180 < math.hypot(q[0] - x, q[1] - y) < 330 and q[2] < g + 160)
        self.add("Leaves_Fountain", "BP_WAR_LCT_LeafWhirl", (x, y, basin[len(basin) // 3] if len(basin) > 20 else g + 8), 0)

    def fires(self):
        """The wished ones, then more: always the house whose fire comes into the most pictures of the widest zoom that have none."""
        for key, size, wish in FIRES:
            if not any(self.burn(key, size, h) for h in self.near_houses(wish, 4200)): self.missing.append("fire " + key)
        views = [v for v in sites.views() if v[2] != "river"]; seen = set(); lit = [o["at"] for o in self.out if o["label"].startswith("Fire_")]
        look = lambda at: {i for i, v in enumerate(views) if sites.on_screen(v[1], at, 0.86)}      # noqa: E731
        for at in lit: seen |= look(at)
        pool = [(h, look((h["at"][0], h["at"][1], h["at"][2] + 0.8 * h["height"]))) for h in sorted(self.houses, key=lambda h: h["label"]) if h["height"] >= 700 and h["triangles"]]; k = 0
        while k < MORE_FIRES and pool:
            h, new = max(pool, key=lambda q: sum(views[i][3] for i in q[1] - seen)); pool = [q for q in pool if q[0] is not h]
            if not new - seen: break
            if any(math.dist(h["at"][:2], f[:2]) < FIRES_APART for f in lit) or not self.burn("More%02d" % k, ("mid", "small")[k % 2], h): continue
            seen |= new; lit.append(h["at"]); k += 1
        self.fire_in_view = {z: round(100 * sum(i in seen for i, v in enumerate(views) if v[2] == z) / sum(v[2] == z for v in views)) for z in ("upper", "river road", "praga")}
        for k, (name, yard, wish) in enumerate(BARRELS):
            at = sites.search(self.rules, self.city, wish, 90, 1500.0, (YARDS[yard][3],) if yard else (), 300)
            if at is None: self.missing.append("barrel " + name); continue
            z = self.city.ground(*at); self.city.taken.append((at[0], at[1], 90, name)); self.add("Barrel_" + name, "MESH:" + BARREL, (*at, z), 40)
            self.add("Fire_Barrel_" + name, "ATM:Fire", (at[0], at[1], z + 78), 0, fire=dict(scale=[0.3, 0.3, 0.34], light=(5.5, 620.0, (1.0, 0.45, 0.14)), light_at=[0, 0, 70], volume=0.45, sound="FireSmall", pitch=1.05, look=k % 6))

    def burn(self, key, size, h):
        """Sets the wall top of this house on fire, if it has one that is not too broken and the smoke hides nothing."""
        s, rng = SIZE[size], self.rng(key); cloth = [o["at"] for o in self.out if "Line" in o["bp"]]
        if h["label"] in self.hosts or h["height"] < 700 or not h["triangles"] or any(math.dist(h["at"][:2], c[:2]) < 2200 for c in cloth): return False
        if "crest" not in h: h["crest"] = sites.crest(h["triangles"])
        edge = sites.roof_edge(h["crest"], s["count"], s["apart"], rng) if h["crest"] else None
        if not edge: return False
        main = max(edge, key=lambda c: c[1]); mid = sum(c[0] for c in edge) / len(edge); column = sites.apply(h["m"], (main[2] - 25, mid, main[1] - 20))
        if self.rules.smoke_hides(column[0], column[1], *s["plume"]): return False
        name = KEY + key; self.hosts[h["label"]] = "SpotHost_" + name; tags, flames = ["SpotOf_" + name], []
        for k, c in enumerate([main] + [c for c in edge if c is not main]):
            f = s["grow"] * (1.0 if k == 0 else rng.uniform(0.68, 0.95)); flames.append((sites.apply(h["m"], (c[2] - 45, c[0], c[1] - 25)), [round(f, 2), round(f, 2), round(f * 1.05, 2)]))
        self.add("Fire_" + key, "ATM:Fire", flames[0][0], h["yaw"], tags=tags, fire=dict(scale=flames[0][1], light=s["light"], light_at=[170, mid - main[0], 65], volume=s["volume"], sound=s["sound"], pitch=round(rng.uniform(0.9, 1.1), 2), look=len(self.hosts) % 6))
        for k, (at, scale) in enumerate(flames[1:]): self.add("Flame_%s_%d" % (key, k), "ATM:Flames", at, 0, scale=scale, tags=tags)
        self.add("Column_" + key, "ATM:" + s["column"], column, 0, tags=tags)
        return True

    def wrecks(self):
        """Burnt-out cars and trucks: (label, x, y, height over their foot)."""
        found = {}
        for p in self.city.parts:
            if "Wreck" in p["owner"] or "Wreck" in p["mesh"] or "Goods_CarBody" in p["owner"]:
                x, y, z = sites.apply(p["m"], [(p["lo"][k] + p["hi"][k]) / 2 for k in range(3)]); tall = p["hi"][2] - p["lo"][2]
                if tall < 450 and tall > found.get(p["owner"], (0, 0, 0))[2]: found[p["owner"]] = (x, y, tall)
        return [(label, *v) for label, v in sorted(found.items())]

    def remains(self):
        """Burnt buildings of the other packages: (label or None, x, y, height over their foot). Terrain's stubs and shells are instances and cannot fall; the open houses of the Old Town can."""
        out, open_house = [], {}
        for p in self.city.parts:
            low, stub = min(p["lo"][2], 0), any(k in p["mesh"] for k in STUBS)
            if not stub and not p["owner"].startswith(OPEN_HOUSES): continue
            x, y, _z = sites.apply(p["m"], [(p["lo"][k] + p["hi"][k]) / 2 for k in range(3)]); tall = p["hi"][2] - low
            if stub: out.append((None, x, y, 40.0))
            elif tall > open_house.get(p["owner"], (0, 0, 0, 0))[3]: open_house[p["owner"]] = (x, y, 60.0, tall)
        return out + [(label, *v[:3]) for label, v in sorted(open_house.items())]

    def mouths(self):
        """Burnt-out arcades and cellars in the slope: (label, x, y, z) in their deepest opening, found with rays from the river side."""
        out, boxes = [], {}
        for p in self.city.parts:
            if p["owner"].startswith("WAR_ESC_Slope") and any(k in p["owner"] for k in SLOPE_RUINS):
                b = boxes.setdefault(p["owner"], list(p["box"])); b[:3] = [min(b[i], p["box"][i]) for i in range(3)]; b[3:] = [max(b[i], p["box"][i]) for i in range(3, 6)]
        for label, b in sorted(boxes.items()):
            x0, y0 = (b[0] + b[3]) / 2, b[4] + 300.0; z0 = self.city.ground(x0, y0) + 170.0; best = None
            for k in range(-5, 6):
                hit = self.city.ray((x0 + 100 * k, y0, z0), (0.0, -1.0, 0.0), 2500.0)
                if hit and hit[1]["owner"] == label and (best is None or hit[0] > best[0]): best = (hit[0], x0 + 100 * k)
            if best: out.append((label, best[1], y0 - best[0] + 60.0, z0 - 40.0))
        return out

    def smoke(self):
        """At craters, heaps, broken houses and wrecks, none over ground that people fight or build on. Of all places it takes the ones that bring smoke into the most
        pictures of the widest zoom that have none yet (sites.views): a random choice left 41 % of the upper city without any."""
        rng, spots = self.rng("smoke"), []; fires = [o["at"] for o in self.out if o["label"].startswith("Fire_") and "Barrel" not in o["label"]]; views = sites.views(); has = [0] * len(views); dark = [0] * len(views)
        for o in self.out:
            if o["bp"].startswith("ATM:") and o["bp"] != "ATM:Flames":
                for i in sites.in_views(views, sites.leaning(o["bp"][4:], *o["at"])): has[i] += 1
                for i in sites.at_edge(views, sites.leaning(o["bp"][4:], *o["at"])) if "Column" in o["bp"] else (): dark[i] += 1
        source = [("crater", centre(r), -40.0, None) for r in self.rules.craters] + [("mound", centre(r), 90.0, None) for r in self.rules.heaps] + [("heap", h["at"][:2], 0.5 * h["height"], h["label"]) for h in self.heaps]
        source += [("rubble", centre(r), 25.0, None) for r in self.rules.rubble + self.rules.ruins]
        source += [("ruin", behind(h), 60.0, h["label"]) for h in self.houses if h["height"] < 1250 or h["triangles"]] + [("wreck", (x, y), 0.6 * tall, label) for label, x, y, tall in self.wrecks()]
        source += [("ruin" if label else "stub", (x, y), up, label) for label, x, y, up in self.remains()] + [("arcade", (x, y), z - self.city.ground(x, y), label) for label, x, y, z in self.mouths()]
        source = [q for q in source if abs(q[1][0]) <= (36000 if q[0] == "stub" else 30500) and abs(q[1][1]) <= (41000 if q[0] == "stub" else 37000)]; rng.shuffle(source); used = set()      # the ring of ruins round the map may smoke too: that is the horizon
        def place(kind, k, n, x, y, z, host):
            used.add(n); spots.append((x, y, kind)); more = dict(host=host) if host else {}
            for i in sites.at_edge(views, sites.leaning("Smoulder_" + kind, x, y, z)) if kind == "Dark" else (): dark[i] += 1
            for i in sites.in_views(views, sites.leaning("Smoulder_" + kind, x, y, z)): has[i] += 1
            self.add("Smoke_%s_%02d" % (kind, k), "ATM:Smoulder_" + kind, (x, y, z), 0, scale=[round(rng.uniform(0.85, 1.2), 2)] * 3, cause=source[n][0], **more)

        made = collections.Counter()
        for kind, wish, far in WISHES:
            free = sorted((math.dist(q[1], wish), n) for n, q in enumerate(source) if n not in used and math.dist(q[1], wish) < far and not self.rules.smoke_hides(*q[1], *SMOULDER[kind][2]) and (q[0] not in ("rubble", "mound") or self.city.blocked(*q[1], 300)))
            if not free: self.missing.append("wished smoke %s at %s" % (kind, wish)); continue
            n = free[0][1]; (x, y), up, host = source[n][1:]; place(kind, made[kind], n, x, y, self.city.ground(x, y) + up, host); made[kind] += 1
        for kind in ("Dark", "Heavy", "Shell", "Wisp"):
            count, apart, plume = SMOULDER[kind]; pool = []; count -= PAID if kind == "Wisp" else 0
            for n, (what, (x, y), up, host) in enumerate(source):
                if what in ("rubble", "mound") and not self.city.blocked(x, y, 300): continue      # drawn in the layout, but nothing stands there: no smoke from empty ground
                if n in used or what == "wreck" and kind != "Wisp" or what in ("heap", "rubble", "arcade", "crater", "mound") and kind in ("Dark", "Heavy") or any(math.dist((x, y), f[:2]) < 1700.0 for f in fires) or self.rules.smoke_hides(x, y, *plume): continue
                z = self.city.ground(x, y) + up; pool.append((n, x, y, z, host, (sites.at_edge if kind == "Dark" else sites.in_views)(views, sites.leaning("Smoulder_" + kind, x, y, z)), 1.3 if what == "crater" else 1.0))
            for k in range(made[kind], count + (made[kind] if kind != "Dark" else 0)):
                free = [q for q in pool if q[0] not in used and all(math.dist(q[1:3], p[:2]) >= (apart if p[2] == kind else 1300.0) for p in spots)]
                if not free: self.missing.append("smoke %s %d of %d" % (kind, k, count)); break
                n, x, y, z, host, seen, _w = max(free, key=lambda q: q[6] * sum(views[i][3] * ((1.0, 0.6, 0.0, -0.6)[min(3, dark[i])] if kind == "Dark" else (1.0, 0.25, 0.08)[min(2, has[i])]) for i in q[5])); place(kind, k, n, x, y, z, host)
        pool = []                                      # gaps that no ruin can fill get a ruin: a burnt-out cellar, or a heap where a cellar has no room
        for x in range(-28000, 28001, 700):
            for y in range(-33000, 33001, 700):
                if sites.zone(y) == "river" or self.rules.why_not(x, y, 420) or self.rules.open_place(x, y, 300) or self.rules.smoke_hides(x, y, *SMOULDER["Wisp"][2]) or self.city.blocked(x, y, 420): continue
                ring = [self.city.ground(x + 400 * math.cos(q), y + 400 * math.sin(q)) for q in (0, 1.05, 2.1, 3.14, 4.19, 5.24)]; z = self.city.ground(x, y)
                if z > (1000 if sites.zone(y) == "upper" else -100) and max(ring + [z]) - min(ring + [z]) < 60:      # not in the river bed, not on the slope
                    pool.append((x, y, z, sites.in_views(views, sites.leaning("Smoulder_Wisp", x, y, z + 60)), not self.rules.why_not(x, y, 560) and not self.city.blocked(x, y, 560)))
        k, self.cellars = 0, []
        while k < GAPS:
            free = [q for q in pool if all(math.dist(q[:2], p[:2]) >= 1500.0 for p in spots + fires)]; best = max(free, key=lambda q: sum(views[i][3] for i in q[3] if not has[i]) * (1.15 if q[4] else 1.0), default=None)
            if not best or not any(not has[i] for i in best[3]): break
            x, y, z, seen, roomy = best; pool.remove(best); kind = "Cellar" if roomy else "L"; beside = self.city.ways_beside(self.rules, x, y, 700.0 if roomy else 480.0)
            if any(w < 1000 and w < before for _n, _d, w, before in beside): continue      # it would leave less than 10 m of a road, convoy way or track free
            spots.append((x, y, "Wisp")); name = "%sCellar%02d" % (KEY, k); self.cellars.append(dict(label="Burnt_%s_%02d" % (kind, k), at=[x, y, round(z)], radius_cm=700 if roomy else 480, ways=[dict(way=n, edge_to_way_cm=d, free_cm=w, free_without_cm=before) for n, d, w, before in beside]))
            for i in seen: has[i] += 1
            self.add("Burnt_%s_%02d" % (kind, k), HEAP + kind, (x, y, z), rng.randrange(0, 360, 15), tags=["SpotHost_" + name]); self.add("Smoke_Gap_%02d" % k, "ATM:Smoulder_Wisp", (x, y, z + (60 if roomy else 130)), 0, scale=[1.15] * 3, tags=["SpotOf_" + name], cause="burnt " + kind); k += 1
        self.dark = {z: [round(100 * sum(n >= k for (_a, _b, q, _c), n in zip(views, dark) if q == z) / sum(q == z for _a, _b, q, _c in views)) for k in (1, 2)] for z in ("upper", "river road", "praga")}      # % of pictures with one, with two dark columns in their outer part
        self.empty_views = sorted(name for (name, _v, zone, _w), n in zip(views, has) if zone != "river" and not n); self.in_view = {z: round(100 * sum(n > 0 for (_a, _b, q, _c), n in zip(views, has) if q == z) / sum(q == z for _a, _b, q, _c in views)) for z in ("upper", "river road", "praga")}

    def check(self):
        """What stands on the ground and yet on the plot of a house, or in a wall."""
        bad = []
        for o in self.out:
            what = o["bp"]
            if what.startswith("ATM:") or o.get("host") or any(k in what for k in ("Flock", "Chimney", "StackWind", "GullCall", "Coo")): continue
            x, y = o["at"][:2]; own, self.city.taken = self.city.taken, []; hit = self.city.in_house(x, y) or self.city.blocked(x, y, 100.0 if "Leaf" not in what else 60.0); self.city.taken = own
            if hit and not (o["label"] == "Leaves_Fountain"): bad.append("%s in %s" % (o["label"], hit))
        return bad

    def free_sky(self, wish, half, low):
        """The nearest circle on which the flock meets no tower and no chimney."""
        def hits(c): return sum(p["box"][5] > self.city.ground(*c) + low for a in range(0, 360, 12) for q in [(c[0] + half[0] * math.cos(math.radians(a)), c[1] + half[1] * math.sin(math.radians(a)))] for p in self.city.near(q[0] - 800, q[1] - 800, q[0] + 800, q[1] + 800) if p["box"][0] < q[0] + 800 and p["box"][3] > q[0] - 800 and p["box"][1] < q[1] + 800 and p["box"][4] > q[1] - 800)
        places = sorted(((wish[0] + dx, wish[1] + dy) for dx in range(-3600, 3601, 600) for dy in range(-3600, 3601, 600)), key=lambda c: math.dist(c, wish)); return next((c for c in places if not hits(c)), wish)

    def tally(self):
        count = dict(collections.Counter(o["bp"] for o in self.out)); return dict(count=count, causes=dict(collections.Counter(o["cause"] for o in self.out if o.get("cause"))), systems=sum(v for k, v in count.items() if k.startswith("ATM:")))

    def make(self):
        for step in (self.ground, self.lines, self.walls, self.birds, self.fires, self.chimneys, self.smoke): step()
        for k, label in enumerate(sorted({o["host"] for o in self.out if o.get("host")})):      # what hangs on a house goes with it
            tag = self.hosts.setdefault(label, "SpotHost_%sHouse%02d" % (KEY, k))
            for o in self.out:
                if o.get("host") == label: o["tags"] = o.get("tags", []) + [tag.replace("SpotHost_", "SpotOf_")]
        return dict(self.tally(), missing=self.missing, in_a_house=self.check(), smoke_in_view_percent=self.in_view, fire_in_view_percent=self.fire_in_view, dark_at_edge_percent=self.dark, views_without_smoke=self.empty_views, cellars=self.cellars)


# ---- the editor -----------------------------------------------------------------------------------------------------------
def matrix(unreal, t):
    axes = [unreal.MathLibrary.transform_direction(t, v) for v in (unreal.Vector(1, 0, 0), unreal.Vector(0, 1, 0), unreal.Vector(0, 0, 1))]; o, s = t.translation, (t.scale3d.x, t.scale3d.y, t.scale3d.z)
    return [[getattr(axes[k], c) * s[k] for k in range(3)] + [getattr(o, c)] for c in "xyz"]


def triangles(unreal, mesh):
    out, lod = [], min(1, mesh.get_num_lods() - 1) if mesh.get_num_triangles(0) > 1500 else 0
    for s in range(mesh.get_num_sections(lod)):
        verts, tris, *_rest = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, lod, s); v = [(p.x, p.y, p.z) for p in verts]
        out += [(v[tris[k]], v[tris[k + 1]], v[tris[k + 2]]) for k in range(0, len(tris) - 2, 3)]
    return out


RANDOM = {"CITY_Trees": (130, 700), "CITY_Logs": (350, 130), "RES_rad": (400, 350), "RES_met": (320, 250)}      # half width, height in cm: trees, logs and resources get another mesh, turn and size at every start of a match, so a fixed block stands for them


def block(half, height):
    """Triangles of three upright blocks inside each other: City.blocked() reads points of the surface, so the middle must not be empty."""
    out = []
    for h in (half, 0.6 * half, 0.2 * half):
        ring = [(-h, -h), (h, -h), (h, h), (-h, h)]
        for a, b in zip(ring, ring[1:] + ring[:1]): out += [((*a, 0), (*b, 0), (*b, height)), ((*a, 0), (*b, height), (*a, height))]
    return out


def read_city(unreal, sub, ground):
    parts, meshes, houses, heaps, tops = [], {}, [], [], {}
    for a in sub.get_all_level_actors():
        label, cls, main = a.get_actor_label(), a.get_class().get_name(), None
        if label.startswith((LIVING, SMOKE, "STAND_", "DECAL_", "VEG_FeatherGrass", "VEG_Fescue", "VEG_Reed", "VEG_Dock")) or isinstance(a, unreal.LandscapeProxy) or cls == "InstancedFoliageActor": continue
        for yard, tag in PARTS_TAG.items():
            if any(str(t) == "WAR_Pocket_" + yard for t in a.tags):
                found = [c.get_world_location() for c in a.get_components_by_tag(unreal.SceneComponent, "SmokeTop")]; tops[yard] = [(p.x, p.y, p.z) for p in found]
        kind = next((k for k in RANDOM if label.startswith(k)), None)
        if kind:
            p, (half, height) = a.get_actor_location(), RANDOM[kind]; meshes.setdefault(kind, block(half, height))
            parts.append(dict(owner=label, mesh=kind, m=((1.0, 0.0, 0.0, p.x), (0.0, 1.0, 0.0, p.y), (0.0, 0.0, 1.0, p.z)), lo=(-half, -half, 0), hi=(half, half, height))); continue
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            mesh = c.get_editor_property("static_mesh")
            if mesh is None or not c.is_visible() or mesh.get_path_name().startswith("/Engine/"): continue
            name, box = mesh.get_name(), mesh.get_bounding_box(); lo, hi = (box.min.x, box.min.y, box.min.z), (box.max.x, box.max.y, box.max.z); tall = hi[2] - lo[2]
            if tall < 30 or max(hi[0] - lo[0], hi[1] - lo[1]) > 9000: continue
            many = isinstance(c, unreal.InstancedStaticMeshComponent)
            for t in [c.get_instance_transform(k, True) for k in range(c.get_instance_count())] if many else [c.get_world_transform()]: parts.append(dict(owner=label, mesh=name, m=matrix(unreal, t), lo=lo, hi=hi))
            if name not in meshes: meshes[name] = triangles(unreal, mesh)
            if not many and (main is None or tall > main["hi"][2] - main["lo"][2]): main = parts[-1]
        if main and cls.startswith(("BP_WAR_House_", "BP_WAR_Heap_")):
            p, lo, hi = a.get_actor_location(), main["lo"], main["hi"]; row = dict(label=label, mesh=main["mesh"], at=(p.x, p.y, p.z), yaw=a.get_actor_rotation().yaw, height=hi[2] - max(lo[2], 0), width=hi[1] - lo[1], depth=hi[0] - lo[0], lo=lo, hi=hi, m=main["m"], triangles=meshes[main["mesh"]])
            (houses if cls.startswith("BP_WAR_House_") else heaps).append(row)
    parts.sort(key=lambda p: (p["owner"], p["mesh"], [round(v, 1) for row in p["m"] for v in row])); houses.sort(key=lambda h: h["label"]); heaps.sort(key=lambda h: h["label"])      # the map lists its actors in another order after each start
    return sites.City(parts, meshes, ground), houses, heaps, tops


def setp(o, **values):
    for k, v in values.items(): o.set_editor_property(k, v)
    return o


def smoke_path(kind):
    """The smoke of ruins, fires and chimneys lies in Threads/; Atmosphere/ itself keeps the flames, the steam and the first, unused smoke."""
    return "Atmosphere/" + ("" if kind.startswith(("Flames", "Steam")) else "Threads/") + "NS_WAR_ATM_" + kind


def spawn(unreal, sub, o, classes, flame, ground):
    """One actor of the plan. Returns a problem or None."""
    bp, atmo = o["bp"], o["bp"].startswith("ATM:"); load, system = unreal.load_asset, None
    if bp.startswith("MESH:"):      # something small without an own Blueprint: no collision, tanks drive through
        mesh = load(bp[5:]); actor = sub.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*o["at"]), unreal.Rotator(roll=0, pitch=0, yaw=o["yaw"])) if mesh else None
        if actor is None: return "missing " + bp
        c = actor.static_mesh_component; c.set_static_mesh(mesh); c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION); setp(c, can_ever_affect_navigation=False, cast_shadow=True, ld_max_draw_distance=20000.0); actor.set_actor_label(LIVING + o["label"]); actor.set_folder_path("Warsaw/Packages/livingcity"); return None
    if atmo and bp != "ATM:Fire":
        cls, system = unreal.NiagaraActor, load(HOME + smoke_path(bp[4:]))
        if system is None: return "missing " + bp
    else:
        path = bp if bp.startswith("/Game/") else HOME + ("Atmosphere/BP_WAR_ATM_Fire" if atmo else bp)
        if path not in classes: classes[path] = unreal.EditorAssetLibrary.load_blueprint_class(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
        cls = classes[path]
        if cls is None: return "missing " + bp
    actor = sub.spawn_actor_from_class(cls, unreal.Vector(*o["at"]), unreal.Rotator(roll=0, pitch=0, yaw=o["yaw"]))
    if actor is None: return "not spawned " + o["label"]
    actor.set_actor_label((SMOKE if atmo else LIVING) + o["label"]); actor.set_folder_path("Warsaw/Packages/livingcity" + ("/Atmosphere" if atmo else ""))
    if o.get("scale"): actor.set_actor_scale3d(unreal.Vector(*o["scale"]))
    if o.get("tags"): actor.set_editor_property("tags", [unreal.Name(t) for t in o["tags"]])
    if system:
        c = actor.get_component_by_class(unreal.NiagaraComponent); c.set_asset(system); c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION); setp(c, can_ever_affect_navigation=False, cast_shadow=False, generate_overlap_events=False)
    if o.get("fire"):
        f, c = o["fire"], {x.get_name(): x for x in actor.get_components_by_class(unreal.SceneComponent)}; power, reach, colour = f["light"]; light = c["FireLight"]
        setp(c["Fire"], relative_scale3d=unreal.Vector(*f["scale"])); light.set_intensity(power); light.set_attenuation_radius(reach); light.set_light_color(unreal.LinearColor(*colour, 1.0)); setp(light, relative_location=unreal.Vector(*f["light_at"])); light.set_light_function_material(flame[f["look"]])
        setp(c["Sound"], sound=load(HOME + "Sounds/S_WAR_LCT_" + f["sound"]), attenuation_settings=load(HOME + "Sounds/Att_WAR_LCT_" + f["sound"]), pitch_multiplier=f["pitch"]); setp(actor, SoundVolume=f["volume"])
    if o.get("host") and not atmo:      # falls with its house, down to the ground
        drop = max(150.0, o["at"][2] - ground(o["at"][0], o["at"][1])); setp(actor, HangsOnHouse=True, CrushSinkDeltaZ=drop, CrushSinkTime=round(0.4 + (drop / 490.0) ** 0.5, 2))
    if o.get("roost"):
        r = o["roost"]; setp(actor, trigger_settings=setp(actor.get_editor_property("trigger_settings"), trigger_radius=700.0 + r["r"]), visuals=setp(actor.get_editor_property("visuals"), flying_mesh=load(HOME + "Meshes/SM_WAR_LCT_Roost%sAir" % ("Gull" if "Gull" in bp else "Pigeon"))), crow_count=r["n"], ground_radius=float(r["r"]), seed=r["seed"])
    if o.get("flock"):
        f = o["flock"]; setp(actor, ellipse=setp(actor.get_editor_property("ellipse"), semi_axis_x=float(f["half"][0]), semi_axis_y=float(f["half"][1]), clockwise=f["clockwise"]), flight_settings=setp(actor.get_editor_property("flight_settings"), seed=f["seed"], bird_count=BIRDS[f["kind"]][0], min_scale=BIRDS[f["kind"]][1], max_scale=BIRDS[f["kind"]][2], height_spread=320.0, height_drift_amplitude=200.0, formation_width=0.0, formation_length=0.62, speed_variation=0.0, play_rate_variation=0.25))
        bird = load(HOME + "Meshes/SM_WAR_LCT_" + BIRDS[f["kind"]][3])
        if bird is None: return "no birds for " + o["label"]
        actor.set_editor_property("bird_mesh", bird); inst = actor.get_editor_property("bird_instances"); inst.set_static_mesh(bird); setp(inst, override_materials=[bird.get_material(0)], cast_shadow=True)
    if "_Chimney" in bp:      # hungry: none, joined: grey, fallen: black
        smoke = [None, load(HOME + smoke_path("Chimney_Grey")), load(HOME + smoke_path("Chimney_Black"))]; setp(actor, StateSteam=smoke)
        if None in smoke[1:] or [x and x.get_name() for x in actor.get_editor_property("StateSteam")] != [x and x.get_name() for x in smoke]: return "chimney without smoke " + o["label"]
    return None


def thaw(rows, hosts, by_label, city):
    """The positions of the last plan on the real map. x and y stay; the height follows the ground or the house. What hung on a house that is gone is dropped."""
    out, notes, gone, lift = [], [], set(), {}
    for label, (tag, at) in hosts.items():
        a, key = by_label.get(label), tag.replace("SpotHost_", "SpotOf_")
        if a is None: gone.add(key); notes.append("gone: " + label); continue
        p = a.get_actor_location(); lift[key] = p.z - at[2]
        if math.dist((p.x, p.y), at[:2]) > 20: notes.append("moved %.0f cm: %s" % (math.dist((p.x, p.y), at[:2]), label))
    for o in rows:
        key = next((t for t in o.get("tags", []) if t.startswith("SpotOf_")), None); own = key and key.startswith("SpotOf_%sCellar" % KEY)
        if key in gone: notes.append("dropped: " + o["label"]); continue
        dz = lift[key] if key and not own else city.ground(*o["at"][:2]) - o["g"]; dz = dz if abs(dz) > 2.0 else 0.0; o["at"][2] = round(o["at"][2] + dz, 1); o["g"] = round(o["g"] + dz, 1)
        if abs(dz) > 20: notes.append("%s %+.0f cm" % (o["label"], dz))
        x, y = o["at"][:2]; stub = o.get("cause") == "stub" and any(k in p["mesh"] for p in city.near(x - 300, y - 300, x + 300, y + 300) for k in STUBS)      # may be lower than anything that blocks
        if o.get("cause") in ("rubble", "mound", "stub") and not stub and not city.blocked(x, y, 300): notes.append("nothing burnt stands there any more: " + o["label"])
        out.append(o)
    return out, notes


def run(world, ground=None, frozen=False, last=None):
    """frozen: no search, the positions of the last plan on the real map (placed_map.json, or the file `last`)."""
    import unreal
    if ground is None: import warsaw_common as pc; ground = pc.ground_z
    old = json.load(open(last or SAVED + "placed_map.json")) if frozen else None      # before anything is removed: without the file nothing changes
    real = world.get_path_name().split(".")[0].endswith("/Ger_Warschau"); sub, removed = unreal.get_editor_subsystem(unreal.EditorActorSubsystem), 0
    for a in list(sub.get_all_level_actors()):
        if a.get_actor_label().startswith((LIVING, SMOKE)): sub.destroy_actor(a); removed += 1
        elif any(str(t).startswith("SpotHost_" + KEY) for t in a.tags): a.set_editor_property("tags", [t for t in a.tags if not str(t).startswith("SpotHost_" + KEY)])
    plan = Plan(*read_city(unreal, sub, ground)); by_label = {a.get_actor_label(): a for a in sub.get_all_level_actors()}
    if frozen:
        plan.out, notes = thaw(old["actors"], old["hosts"], by_label, plan.city); plan.hosts = {k: v[0] for k, v in old["hosts"].items() if k in by_label}; plan.missing = old["missing"]
        report = {k: old.get(k) for k in ("missing", "fire_in_view_percent", "smoke_in_view_percent", "dark_at_edge_percent", "views_without_smoke", "cellars")}; report.update(plan.tally(), in_a_house=plan.check(), frozen=notes)
    else:
        report = plan.make()
        for o in plan.out: o["g"] = round(ground(*o["at"][:2]), 1)
    for label, tag in plan.hosts.items(): by_label[label].set_editor_property("tags", list(by_label[label].tags) + [unreal.Name(tag)])
    where = lambda label: [round(v, 1) for v in by_label[label].get_actor_location().to_tuple()]      # noqa: E731
    flame, classes = [unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/Berlin/Atmosphere/MI_LF_BerlinAtmo_Flame_%d" % i) for i in range(6)], {}
    problems = sorted({p for p in (spawn(unreal, sub, o, classes, flame, ground) for o in plan.out) if p})
    report.update(removed=removed, houses=len(plan.houses), heaps=len(plan.heaps), parts=len(plan.city.parts), problems=problems)
    for name in ["placed.json"] + ["placed_map.json"] * (real and not frozen): json.dump(dict(report, hosts={k: (t, where(k)) for k, t in plan.hosts.items()}, actors=plan.out), open(SAVED + name, "w"), indent=1)
    unreal.log_warning("WARLCT placed %s" % json.dumps(report)[:3000])
    return "%s%d actors, %d smoke and fire systems, missing %s, in a house %s, problems %s" % ("FROZEN %s, " % report["frozen"] if frozen else "", len(plan.out), report["systems"], plan.missing, report["in_a_house"], problems)

"""Puts the riverside objects on Ger_Warschau by rule. Saved/Warsaw/living_river/place.py hands run(world) to the map importer.

Can be run again: it removes its own actors (WAR_LRV_*) and its SpotHost_ tags first. Run it AFTER every other package: hulls, steamer,
walls and free ground are found by traces. Every object has a list of candidate places; the first one that keeps clear of roads, raid
tracks, crossings, resource fields and everything that stands there is taken, or the object is left out and the reason is written down.

    python lrv_place.py      -> the same rules without Unreal: heights from terrain's height file, buildings from the layout;
                                writes Saved/Warsaw/living_river/offline_plan.json and test/offline_plan.jpg

What was placed, and what was left out and why: Saved/Warsaw/living_river/placed.json.
"""
import json
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lrv_coverage as coverage   # noqa: E402

try:
    import unreal
except ImportError:
    unreal = None

ROOT = "D:/UE5Projects/RTS_Survival/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingRiver/BP_WAR_LRV_"
THISTLE = "/Game/RTS_Survival/Blueprints/Environment/CrushableInstancedActor/DryScrub/BP_CrushableScrub_Thistle"
SMOULDER = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity/Atmosphere/NS_WAR_ATM_Smoulder_Shell"      # Living City's thin smoke, used as it is
SAVED = ROOT + "Saved/Warsaw/living_river/"
PREFIX, FOLDER, KEY = "WAR_LRV_", "Warsaw/Packages/living_river", "WARLRV_"
LAYOUT = json.load(open(ROOT + "MapDesigner/Warsaw/warsaw_C.layout.json", encoding="utf-8"))
FEAT, REG = {f["id"]: f for f in LAYOUT["features"]}, {r["id"]: r for r in LAYOUT["regions"]}
PATHS = {p["id"]: p for p in LAYOUT["paths"]}
WEST, EAST = [tuple(p) for p in REG["sludge_w"]["line"]], [tuple(p) for p in REG["sludge_e"]["line"]]
SLUDGE_Z = -340.0                # the River package's sludge surface (no collision)
WIND = 40.0                      # yaw of the wind on this map: chaff and dust run along it
CAMERA = 90.0                    # fronts face east: the camera looks west
CROSSINGS = [(FEAT[k]["at"], w) for k, w in (("ford_e", 1200), ("ford_e2", 300), ("cr_n", 500), ("cr_m", 300), ("cr_s", 700))]
KEEP = [((9500, 30500), 6000)] + [((9500, 24000), 1500)] + [(FEAT[k]["at"], 1900) for k in ("rad_base", "met_base", "rad_island", "met_island")]
ZOO = [((29150, 8780), 680), ((29100, 10560), 800), ((26150, 8560), 880), ((26120, 10560), 700), ((23250, 8680), 960), ((22900, 10480), 760), ((23000, 12430), 700)]   # Escarpment's pits (terrain_spec.json) and its round cage
KEEP += [(f["at"], f["radius"]) for f in LAYOUT["features"] if f.get("wa") == "spawn"] + [(f["at"], 650) for f in LAYOUT["features"] if f.get("wa") in ("garrison", "ambush")]
CLEAR = 300.0
# things that may touch ours: grass, stains, mud plates, and the rails a wagon stands on
SOFT = ("VEG_", "DECAL_", "WAR_RIV_I_MudPlates", "WAR_RIV_I_Flotsam", "WAR_VLT_RailTracks")
HARD = ("VEG_Blackthorn",)
# footprint radius for the free-ground test (cm)
SIZE = dict(HatchCover=240, Gangway=200, BellBuoy=230, RiverGauge=130, ReedBed=380, SludgeHeave=300, DustStreak=300, SignalArm=130, WagonTarp=480, ApeCage=290, PragaShrine=180,
            BathingCabins=380, GrainConveyor=480, ChaffCyclone=170, HarvestBanner=170, Thistle=150, FerryCable=0, SteamerAwning=0, SandBoat=480, FairwayWisps=560, MarshFog=0, Smoulder=0)
FOG_Z = SLUDGE_Z + 38.0          # knee high over the sludge
# fillers for views without movement: how many at most, distance to the next one of its kind, preference
FILL = dict(SandBoat=(7, 5000, 1.3), FairwayWisps=(9, 4000, 1.25), MarshFog=(12, 3000, 1.15), BellBuoy=(8, 3500, 1.0), HatchCover=(10, 3000, 0.95), BathingCabins=(6, 5000, 0.9))


# ---- geometry ------------------------------------------------------------------------------------------------------------
def seg_dist(x, y, points):
    best = 1e12
    for (x0, y0), (x1, y1) in zip(points[:-1], points[1:]):
        dx, dy = x1 - x0, y1 - y0
        t = max(0.0, min(1.0, ((x - x0) * dx + (y - y0) * dy) / (dx * dx + dy * dy)))
        best = min(best, math.hypot(x - x0 - t * dx, y - y0 - t * dy))
    return best


def on_line(points, x):
    """(y, heading) of a south-north line at map x."""
    for (x0, y0), (x1, y1) in zip(points[:-1], points[1:]):
        if min(x0, x1) <= x <= max(x0, x1):
            return y0 + (y1 - y0) * (x - x0) / (x1 - x0), math.degrees(math.atan2(y1 - y0, x1 - x0))
    return None, 0.0


def beside(points, x, offset, turn=0.0):
    """A place `offset` cm east (+) or west (-) of a channel line."""
    y, h = on_line(points, x)
    if y is None:
        return None
    a = math.radians(h)
    return x - math.sin(a) * offset, y + math.cos(a) * offset, h + turn


def along(path, step, start, offset):
    left, result = start, []
    pts = PATHS[path]["points"]
    for (x0, y0), (x1, y1) in zip(pts[:-1], pts[1:]):
        length, h = math.hypot(x1 - x0, y1 - y0), math.atan2(y1 - y0, x1 - x0)
        while left <= length:
            result.append((x0 + math.cos(h) * left - math.sin(h) * offset, y0 + math.sin(h) * left + math.cos(h) * offset, math.degrees(h)))
            left += step
        left -= length
    return result


def around(at, radii, yaw=None, phase=0.3, count=12):
    result = []
    for r in radii:
        for k in range(count):
            a = phase + 2 * math.pi * k / count
            result.append((at[0] + r * math.cos(a), at[1] + r * math.sin(a), math.degrees(a) if yaw is None else yaw))
    return result


def in_way(kind, x, y, r):
    """Why the place is not ours: roads, raid tracks, crossings, fields, garrisons, the base."""
    if abs(x) > 30600 or abs(y) > 37000:
        return "edge of the map"
    for p in LAYOUT["paths"] if kind != "MarshFog" else ():
        if p["id"].startswith("rail_"):
            if kind not in ("WagonTarp", "SignalArm") and seg_dist(x, y, [tuple(q) for q in p["points"]]) < 170 + r:
                return "rail"
            continue
        margin = 420.0 if p["kind"] == "track" else 130.0
        if seg_dist(x, y, [tuple(q) for q in p["points"]]) < p["width"] / 2 + margin + r * 0.8:
            return p["id"]
    if kind not in ("SludgeHeave", "FerryCable", "MarshFog") and min(seg_dist(x, y, WEST), seg_dist(x, y, EAST)) < 1000.0 + r * 0.8:
        return "in the sludge"
    if kind == "MarshFog":                                 # a thin sheet at knee height: only the crossings themselves stay clear
        return "crossing" if any(math.hypot(x - at[0], y - at[1]) < half + 700 for at, half in CROSSINGS) else None
    for at, half in CROSSINGS:
        if math.hypot(x - at[0], y - at[1]) < half + 1500 + r:
            return "crossing"
    for at, radius in KEEP:
        if math.hypot(x - at[0], y - at[1]) < radius + r:
            return "kept free"
    for at, radius in ZOO:
        if math.hypot(x - at[0], y - at[1]) < radius + r + 60:
            return "zoo pit"
    return None


# ---- two worlds ----------------------------------------------------------------------------------------------------------
class Offline:
    """Terrain's height file and the layout's building footprints."""
    def __init__(self):
        import sys
        sys.path.insert(0, ROOT + "Source/Tools/WarsawMap/river")
        import river_line
        self.river, self.shapes = river_line, []
        for r in LAYOUT["regions"]:
            if r["kind"] != "rock":
                continue
            if "polygon" in r:
                poly = [tuple(p) for p in r["polygon"]]
            elif "rect" in r:
                (cx, cy), (w, h), a = r["rect"]["at"], r["rect"]["size"], math.radians(r["rect"].get("yaw", 0))
                poly = [(cx + u * w / 2 * math.cos(a) - v * h / 2 * math.sin(a), cy + u * w / 2 * math.sin(a) + v * h / 2 * math.cos(a)) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
            else:
                continue
            self.shapes.append((r["id"], poly))
        self.placed = []

    def height(self, x, y):
        return float(self.river.ground_z(x, y))

    def clash(self, x, y, z, r):
        for name, poly in self.shapes:
            if bool(self.river._inside(x, y, poly)) or seg_dist(x, y, poly + poly[:1]) < r + 100:
                return name
        return None

    def spawn(self, kind, n, x, y, z, yaw, host, pitch=0.0):
        self.placed.append((kind, x, y))

    def open_ahead(self, x, y, z, yaw):
        return True

    def has(self, kind):
        return True

    def deck(self, x, y):
        return self.height(x, y) + 250.0

    def ship(self, name, at, yaw):
        return at[0], at[1], self.height(*at), yaw, None


class Map:
    """The open editor world: traces, and the size of every mesh that stands there."""
    def __init__(self, world, spawner):
        self.w, self.spawner, self.mine, self.classes, self.things, self.soft = world, spawner, [], {}, [], []
        self.sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        self.removed = self.clear()
        self.collect()

    def clear(self):
        n = 0
        for a in self.sub.get_all_level_actors():
            tags = [str(t) for t in a.get_editor_property("tags")]
            if any(t.startswith("SpotHost_" + KEY) for t in tags):
                a.set_editor_property("tags", [t for t in tags if not t.startswith("SpotHost_" + KEY)])
            if a.get_actor_label().startswith(PREFIX):
                a.destroy_actor()
                n += 1
        return n

    def ray(self, a, b, ignore=()):
        hit = unreal.SystemLibrary.line_trace_single(self.w, unreal.Vector(*a), unreal.Vector(*b), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, self.mine + list(ignore),
                                                     unreal.DrawDebugTrace.NONE, True)
        h = hit.to_tuple() if hit is not None else None
        return (h[4], h[6], h[9]) if h and h[0] else None

    def height(self, x, y):
        """Top of the landscape under whatever stands on it."""
        ignore = []
        for _ in range(14):
            r = self.ray((x, y, 9000.0), (x, y, -3000.0), ignore)
            if r is None:
                return None
            if isinstance(r[2], unreal.LandscapeProxy):
                return r[0].z
            ignore.append(r[2])
        return None

    def collect(self):
        for actor in self.sub.get_all_level_actors():
            if isinstance(actor, unreal.LandscapeProxy) or actor.get_editor_property("hidden"):
                continue
            label = actor.get_actor_label()
            if label.startswith(SOFT) and not label.startswith(HARD):
                self.soft.append(actor)
                continue
            for comp in actor.get_components_by_class(unreal.StaticMeshComponent):
                mesh = comp.get_editor_property("static_mesh")
                if mesh is None or not comp.is_visible():
                    continue
                box = mesh.get_bounding_box()
                many = isinstance(comp, unreal.InstancedStaticMeshComponent)
                for pose in ([comp.get_instance_transform(i, True) for i in range(comp.get_instance_count())] if many else [comp.get_world_transform()]):
                    p = [unreal.MathLibrary.transform_location(pose, unreal.Vector(a, b, c)) for a in (box.min.x, box.max.x) for b in (box.min.y, box.max.y) for c in (box.min.z, box.max.z)]
                    mx, my = (p[0].x + p[7].x) / 2, (p[0].y + p[7].y) / 2
                    yaw = math.radians(pose.rotation.rotator().yaw)
                    hx = max(abs((q.x - mx) * math.cos(yaw) + (q.y - my) * math.sin(yaw)) for q in p)
                    hy = max(abs(-(q.x - mx) * math.sin(yaw) + (q.y - my) * math.cos(yaw)) for q in p)
                    if max(hx, hy) <= 500.0:             # bigger things are met by rays: a box round a ruin says nothing
                        self.things.append((mx, my, hx, hy, yaw, min(q.z for q in p), max(q.z for q in p), actor.get_actor_label()))

    def clash(self, x, y, z, r):
        need = max(CLEAR, r + 100.0)
        for ox, oy, hx, hy, yaw, low, top, label in self.things:
            if top < z + 30.0 or low > z + 600.0 or abs(ox - x) > 1600.0 or abs(oy - y) > 1600.0:
                continue
            dx, dy = (x - ox) * math.cos(yaw) + (y - oy) * math.sin(yaw), -(x - ox) * math.sin(yaw) + (y - oy) * math.cos(yaw)
            if math.hypot(max(0.0, abs(dx) - hx), max(0.0, abs(dy) - hy)) < need:
                return label
        for k in range(24):
            a = math.pi * k / 12
            q = self.ray((x, y, z + 60.0), (x + need * math.cos(a), y + need * math.sin(a), z + 60.0), self.soft)
            if q and not isinstance(q[2], unreal.LandscapeProxy):
                return q[2].get_actor_label()
        for dx, dy in ((0, 0), (0.6, 0), (-0.6, 0), (0, 0.6), (0, -0.6)):
            q = self.ray((x + dx * need, y + dy * need, z + 900.0), (x + dx * need, y + dy * need, z + 25.0), self.soft)
            if q and not isinstance(q[2], unreal.LandscapeProxy):
                return q[2].get_actor_label()
        return None

    def has(self, kind):
        """The object is built (the map importer may run while a new one is still on its way)."""
        path = THISTLE if kind == "Thistle" else SMOULDER if kind == "Smoulder" else HOME + kind
        return unreal.EditorAssetLibrary.does_asset_exist(path)

    def deck(self, x, y):
        q = self.ray((x, y, 3000.0), (x, y, -1000.0), self.soft)
        return q[0].z if q else None

    def sees(self, eye, q):
        """Nothing stands between the camera and a point (the last metre does not count: that is the object itself)."""
        d = [b - a for a, b in zip(eye, q)]
        f = 1.0 - 100.0 / math.sqrt(sum(v * v for v in d))
        return self.ray(eye, [a + v * f for a, v in zip(eye, d)]) is None

    def spawn_smoke(self, n, x, y, z):
        at, rot = unreal.Vector(x, y, z), unreal.Rotator(0, 0, 0)
        a = self.spawner(unreal.NiagaraActor, at, rot) if self.spawner else self.sub.spawn_actor_from_class(unreal.NiagaraActor, at, rot)
        a.set_actor_location_and_rotation(at, rot, False, True)
        a.set_actor_label("%sSmoulder_%02d" % (PREFIX, n))
        a.set_folder_path(FOLDER)
        c = a.get_component_by_class(unreal.NiagaraComponent)
        c.set_asset(unreal.load_asset(SMOULDER))
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        for k, v in (("can_ever_affect_navigation", False), ("cast_shadow", False), ("generate_overlap_events", False)):
            c.set_editor_property(k, v)
        self.mine.append(a)
        return a

    def spawn(self, kind, n, x, y, z, yaw, host, pitch=0.0):
        if kind == "Smoulder":
            return self.spawn_smoke(n, x, y, z)
        path = THISTLE if kind == "Thistle" else HOME + kind
        if kind not in self.classes:
            self.classes[kind] = unreal.EditorAssetLibrary.load_blueprint_class(path)
            if self.classes[kind] is None:
                raise RuntimeError("missing class " + path)
        at, rot = unreal.Vector(x, y, z), unreal.Rotator(0, pitch, yaw)
        a = self.spawner(self.classes[kind], at, rot) if self.spawner else self.sub.spawn_actor_from_class(self.classes[kind], at, rot)
        a.set_actor_location_and_rotation(at, rot, False, True)
        a.set_actor_label("%s%s_%02d" % (PREFIX, kind, n))
        a.set_folder_path(FOLDER)
        if host is not None:                             # the piece goes when its host is destroyed (URTSHostBoundSpotSubsystem)
            key = "%s%s_%02d" % (KEY, kind, n)
            host.set_editor_property("tags", list(host.get_editor_property("tags")) + ["SpotHost_" + key])
            a.set_editor_property("tags", ["SpotOf_" + key])
        self.mine.append(a)
        return a

    def open_ahead(self, x, y, z, yaw):
        """Nothing in the way of the chaff for 11 m down the wind, at three heights."""
        a = math.radians(yaw)
        for h, side in ((150, 0), (420, 0), (560, 0), (420, 150), (420, -150)):
            q = self.ray((x + 200 * math.cos(a), y + 200 * math.sin(a), z + h), (x + 1100 * math.cos(a) - side * math.sin(a), y + 1100 * math.sin(a) + side * math.cos(a), z + h), self.soft)
            if q and not isinstance(q[2], unreal.LandscapeProxy):
                return False
        return True

    def ship(self, name, at, yaw):
        """(x, y, z, yaw, actor) of one of River's ships. Its collision is plain boxes, so places on it are known from the model, not from rays."""
        for a in self.sub.get_all_level_actors():
            if a.get_actor_label() == "WAR_RIV_" + name:
                p = a.get_actor_location()
                return p.x, p.y, p.z, a.get_actor_rotation().yaw, a
        return None


# ---- the rules -----------------------------------------------------------------------------------------------------------
class Rules:
    def __init__(self, world):
        self.w, self.taken, self.report, self.rng = world, [], dict(counts={}, placed=[], skipped=[]), random.Random(1976)

    def put(self, kind, x, y, z, yaw, why, host=None, pitch=0.0):
        n = self.report["counts"].get(kind, 0)
        self.w.spawn(kind, n, x, y, z, yaw, host, pitch)
        self.report["counts"][kind] = n + 1
        self.report["placed"].append(dict(label="%s%s_%02d" % (PREFIX, kind, n), at=[round(x), round(y), round(z)], yaw=round(yaw % 360, 1), pitch=round(pitch, 1), why=why, host=host.get_actor_label() if host else None))
        if SIZE[kind]:
            self.taken.append((x, y, SIZE[kind]))

    def skip(self, kind, why):
        self.report["skipped"].append("%s: %s" % (kind, why))

    def first_free(self, kind, spots, why, slope=70.0, gap=350.0, z_fixed=None, free_test=True, quiet=False):
        """Takes the first good place out of `spots`. gap: distance to our other pieces."""
        if not self.w.has(kind):
            return False if quiet else self.skip(kind, "%s: not built yet" % why)
        r, reasons = SIZE[kind], {}
        for spot in spots:
            if spot is None:
                continue
            x, y, yaw = spot
            reason, z = in_way(kind, x, y, r), 0.0
            if reason is None and kind != "MarshFog" and any(math.hypot(x - a, y - b) < r + c + gap for a, b, c in self.taken):
                reason = "own piece near"
            if reason is None:
                z = self.w.height(x, y)
                near = [self.w.height(x + r * 0.7 * math.cos(a), y + r * 0.7 * math.sin(a)) for a in (0, 1.57, 3.14, 4.71)]
                if z is None or None in near:
                    reason = "no ground"
                elif z_fixed is None and max(near + [z]) - min(near + [z]) > slope:
                    reason = "slope"
            if reason is None and kind == "DustStreak":          # a flat sheet: over the highest bump under its 24 x 4 m, or it is buried
                a = math.radians(yaw)
                under = [self.w.height(x + u * math.cos(a) - v * math.sin(a), y + u * math.sin(a) + v * math.cos(a)) for u in range(-900, 901, 300) for v in (-150, 0, 150)]
                if None in under or max(under) - min(under) > 90:
                    reason = "uneven"
                else:
                    near = [sorted(under)[-3]]
                    z = near[0]
            if reason is None and kind == "ChaffCyclone" and not self.w.open_ahead(x, y, z, yaw):
                reason = "wall down the wind"
            if reason is None and free_test:
                reason = self.w.clash(x, y, z, r)
            if reason is None:
                self.put(kind, x, y, z_fixed if z_fixed is not None else min(near + [z]), yaw, why)
                return True
            reasons[reason] = reasons.get(reason, 0) + 1
        if quiet:
            return False
        self.skip(kind, "%s: no free place (%s)" % (why, ", ".join("%s %d" % q for q in sorted(reasons.items(), key=lambda q: -q[1])[:6])))
        return False

    # -- the river
    def hulls(self):
        ship = self.w.ship("wreck_1", FEAT["wreck_1"]["at"], FEAT["wreck_1"]["yaw"])
        if ship:                                         # the sand barge: a hatch frame sunk into its hold, bottom in the sand, top level with the coaming
            x, y, z, yaw, host = ship
            a = math.radians(yaw)
            self.put("HatchCover", x + 500 * math.cos(a) + 35 * math.sin(a), y + 500 * math.sin(a) - 35 * math.cos(a), z + 100, yaw - 4, "in the hold of the sand barge", host)
        else:
            self.skip("HatchCover", "River's sand barge WAR_RIV_wreck_1 is not on the map")
        for name in ("wreck_3", "wreck_4", "wreck_6", "cover_2"):
            f = FEAT[name]
            a = math.radians(f["yaw"])
            spots = [(f["at"][0] + u * math.cos(a) - v * math.sin(a), f["at"][1] + u * math.sin(a) + v * math.cos(a), f["yaw"] + 25)
                     for v in (620, -620, 800, -800, 1050, -1050) for u in (0, 400, -400, 800, -800, 1200, -1200)]
            self.first_free("HatchCover", spots, "in the sand beside " + name, 90)
        self.gangway()

    def gangway(self):
        """Hinged on the edge of the steamer's promenade deck (429 cm up, 315 cm from the middle). The pitch brings the foot onto the sand."""
        r = REG["steamer"]["rect"]
        ship = self.w.ship("Steamer", r["at"], r["yaw"])
        if not ship:
            return self.skip("Gangway", "River's steamer WAR_RIV_Steamer is not on the map")
        x, y, z, yaw, host = ship
        a = math.radians(yaw)
        for side in (1, -1):                             # +1: the east side, which the camera sees
            for u in (1080, 1240, -1000, -1300):
                nx, ny = -math.sin(a) * side, math.cos(a) * side
                hx, hy, hz = x + u * math.cos(a) + nx * 315, y + u * math.sin(a) + ny * 315, z + 422
                foot = self.w.height(hx + nx * 590, hy + ny * 590)
                if foot is None or in_way("Gangway", hx + nx * 590, hy + ny * 590, 100):
                    continue
                pitch = math.degrees(math.atan2(335, 620)) - math.degrees(math.asin(min(0.95, max(0.0, (hz - foot - 6) / 704.7))))
                if -16 < pitch < 8:
                    return self.put("Gangway", hx, hy, hz, math.degrees(math.atan2(ny, nx)), "side of the stranded steamer", host, pitch)
        self.skip("Gangway", "the sand beside the steamer is too low or too high for it")

    def wrecks(self):
        """What moves on River's hulls: the torn awning of the steamer, and thin smoke out of a tug and a lighter whose coal still glows."""
        r = REG["steamer"]["rect"]
        ship = self.w.ship("Steamer", r["at"], r["yaw"])
        if ship and self.w.has("SteamerAwning"):          # on the four hoops of the promenade deck: x -15.5 to -6.5 m, top 6.29 m
            x, y, z, yaw, host = ship
            a = math.radians(yaw)
            self.put("SteamerAwning", x - 1100 * math.cos(a), y - 1100 * math.sin(a), z + 629, yaw, "awning frame of the steamer", host)
        else:
            self.skip("SteamerAwning", "no steamer, or not built yet")
        for name, along_, why in (("wreck_4", 250, "coal still glowing in the tug at the island"), ("wreck_2", -200, "coal still glowing in the lighter in the north")):
            ship = self.w.ship(name, FEAT[name]["at"], FEAT[name]["yaw"])
            if not ship or not self.w.has("Smoulder"):
                self.skip("Smoulder", "%s: no ship or no smoke system" % why)
                continue
            a = math.radians(ship[3])
            x, y = ship[0] + along_ * math.cos(a), ship[1] + along_ * math.sin(a)
            z = self.w.deck(x, y)
            self.put("Smoulder", x, y, (z if z is not None else ship[2] + 200) - 25, 0.0, why)

    def fill(self):
        """Every picture over the bed shows something that moves: looks for views without, and takes the filler that helps most of them."""
        rows, sizes, sees = coverage.views(), coverage.load_sizes(), getattr(self.w, "sees", None)
        empty = set(range(len(rows)))
        for p in self.report["placed"]:
            empty -= set(coverage.seen_by(rows, sizes, coverage.kind_of(p["label"]), p["at"], p["yaw"], sees))
        self.report["empty_before_fill"] = len(empty)
        spots = []
        for x in range(-29500, 29600, 500):
            for line in (WEST, EAST):
                y, h = on_line(line, x)
                if y is not None:
                    spots += [("MarshFog", (x, y + o, h)) for o in (0, 450, -450)] + [("FairwayWisps", beside(line, x, o, 12.0)) for o in (1700, -1700, 2000, -2000)]
            for y in range(-4000, 17001, 500):
                if coverage.bed(x, y) and y > on_line(EAST, x)[0] + 1200 if on_line(EAST, x)[0] is not None else False:
                    spots.append(("BathingCabins", (x, y, CAMERA + 14)))                 # only on the beach of Praga
                if coverage.bed(x, y):
                    spots += [("HatchCover", (x, y, x * 0.071 % 360)), ("BellBuoy", (x, y, x * 0.053 % 360)), ("SandBoat", (x, y, 18.0 if (x // 500 + y // 500) % 2 else -20.0))]
        cover = []
        for kind, s in spots:
            z = FOG_Z if kind == "MarshFog" else -250.0
            c = set(coverage.seen_by(rows, sizes, kind, (s[0], s[1], z), s[2]))
            if c & empty:
                cover.append((kind, s, c))
        mine = {k: [p["at"] for p in self.report["placed"] if coverage.kind_of(p["label"]) == k] for k in FILL}
        while empty and cover:
            cover.sort(key=lambda q: -sum(1 if "@" in rows[i][0] else 12 for i in q[2] & empty) * FILL[q[0]][2])      # terrain's own pictures first
            kind, s, c = cover.pop(0)
            if not c & empty:
                break
            most, apart, _w = FILL[kind]
            if len(mine[kind]) >= most or any(math.hypot(s[0] - q[0], s[1] - q[1]) < apart for q in mine[kind]):
                continue
            fog = kind == "MarshFog"                             # a sheet touches nothing: no test for free ground
            if self.first_free(kind, [s], "a view without movement", 110 if kind == "SandBoat" else 140 if kind == "FairwayWisps" else 90, 250.0, FOG_Z if fog else None, not fog, True):
                mine[kind].append(s)
                empty -= set(coverage.seen_by(rows, sizes, kind, self.report["placed"][-1]["at"], s[2], sees))
        self.report["empty_after_fill"] = [rows[i][0] for i in sorted(empty)]

    def channels(self):
        def dry(x, line, offs, turn=0.0):
            return [beside(line, x + dx, o, turn) for dx in (0, 350, -350, 700, -700, 1100, -1100) for o in offs]
        for x, line in ((13500, WEST), (2600, WEST), (-11200, WEST), (-23500, WEST), (-19500, EAST)):       # the old ferries
            done = False
            for dx in (0, 400, -400, 800, -800, 1200, -1200, 1700, -1700):
                y, h = on_line(line, x + dx)
                if y is None or done:
                    continue
                a = math.radians(h + 90)
                ends = [(x + dx + s * 1320 * math.cos(a), y + s * 1320 * math.sin(a)) for s in (-1, 1)]
                z = [self.w.height(*e) for e in ends]
                if None in z or abs(z[0] - z[1]) > 130 or any(in_way("FerryCable", *e, 160) or self.w.clash(*e, zz, 60) or any(math.hypot(e[0] - p, e[1] - q) < c + 300 for p, q, c in self.taken) for e, zz in zip(ends, z)) \
                        or in_way("FerryCable", x + dx, y, 100):
                    continue
                self.put("FerryCable", x + dx, y, min(z), h + 90, "old ferry over the %s channel" % ("west" if line is WEST else "east"))
                self.taken += [(*ends[0], 200), (*ends[1], 200)]
                done = True
            if not done:
                self.skip("FerryCable", "at x %d: no two free banks" % x)
        for x, line, side in ((26500, WEST, 1), (17500, WEST, -1), (-2200, WEST, 1), (-26000, WEST, 1), (-8300, EAST, -1)):
            self.first_free("BellBuoy", dry(x, line, (side * 1480, side * 1700, -side * 1480, side * 1950), 35), "fairway, edge of the channel", 90)
        for x, line, side in ((10700, WEST, 1), (-7600, WEST, -1), (-18900, WEST, 1), (-6000, EAST, 1)):
            y_h = dry(x, line, (side * 1250, side * 1400, side * 1600, -side * 1400))
            self.first_free("RiverGauge", [(s[0], s[1], CAMERA + 12) if s else None for s in y_h], "gauge near a crossing", 90)
        spots = [(x, line) for x, line in ((24800, WEST), (15600, WEST), (5200, WEST), (900, WEST), (-9200, WEST), (-12900, WEST), (-21000, WEST), (-28000, WEST), (-10300, EAST), (-23000, EAST), (4800, EAST), (17000, EAST))]
        for k, (x, line) in enumerate(spots):                                                             # gas under the sludge
            self.first_free("SludgeHeave", [beside(line, x + dx, o, 50.0 * k) for dx in (0, 500, -500, 1000, -1000) for o in ((-1) ** k * 260, (-1) ** k * -260, 0)], "sludge channel", z_fixed=SLUDGE_Z, free_test=False)
        for k, x in enumerate(range(-27500, 28001, 3900)):                                                # reeds: both banks in turn, and the east channel
            line = EAST if k % 3 == 2 else WEST
            side = 1 if k % 2 else -1
            self.first_free("ReedBed", dry(x, line, (side * 1420, side * 1650, -side * 1420, side * 1900), 40.0 * k), "bank of the channel", 140, 200.0)

    def island(self):
        for x, y in ((-19000, 10400), (-15200, 8600), (-9800, 7500), (-3600, 6700), (3600, 9100), (11600, 4000)):
            self.first_free("ReedBed", around((x, y), (0, 400, 800, 1200), None, 0.2), "island shore", 140, 200.0)
        for x, y in ((-18200, 9500), (-7000, 11400), (1200, 8000), (9500, 4300)):
            self.first_free("Thistle", around((x, y), (0, 350, 700, 1100), None, 0.5), "island", 120, 200.0)
        for x, y in ((21500, 4300), (15500, 7600), (5200, 10900), (-1800, 11300), (-9000, 12400), (-17200, 11000), (-24500, 11700), (24500, -2500), (-27500, 9800), (-5800, 9900)):
            self.first_free("DustStreak", around((x, y), (0, 400, 800, 1200, 1600, 2000), WIND, 0.4), "open bed", 90, 500.0)

    # -- Praga
    def praga(self):
        for path, start, off in (("rail_1", 4200, 260), ("rail_1", 13500, 260), ("rail_4", 3600, -270), ("rail_3", 9500, -270)):
            self.first_free("SignalArm", [(x, y, CAMERA) for s in (0, 500, 1000, 1500, -500, -1000) for x, y, _h in along(path, 1e6, start + s, off)], "goods yard, " + path, 60)
        for path, start in (("rail_4", 5200), ("rail_3", 6200), ("rail_4", 11200), ("rail_2", 15500)):
            self.first_free("WagonTarp", [p for s in (0, 700, 1400, 2100, -700, -1400, 2800) for p in along(path, 1e6, start + s, 0)], "on " + path, 60)
        zoo = REG["zoo"]["rect"]["at"]
        for dx, dy in ((-2600, 900), (900, 1300), (2700, -900)):
            self.first_free("ApeCage", sorted(((x, y, CAMERA + 8) for x in range(21700, 30400, 350) for y in range(7700, 13500, 350)), key=lambda p: math.hypot(p[0] - zoo[0] - dx, p[1] - zoo[1] - dy)), "Praga zoo", 110, 900.0)
        for at in ((2500, 22300), (-8600, 24600), (-20500, 21700), (13800, 20200), (-24000, 27400)):
            self.first_free("PragaShrine", around(at, (0, 400, 800, 1200, 1700), CAMERA - 10), "Praga yard", 60)
        for x, y in ((-24500, 17100), (-8800, 15300), (1800, 13600), (14200, 9600)):
            self.first_free("BathingCabins", around((x, y), (0, 450, 900, 1400), CAMERA + 14), "Praga beach", 110)

    # -- the Citadel and Harvest's posts
    def harvest(self):
        self.first_free("GrainConveyor", around((21300, -16300), (0, 400, 800, 1200, 1700), 20) + around((19500, -18000), (900, 1400), 20), "between seed vault and grain store", 60)
        self.first_free("GrainConveyor", around((-15600, 27200), (0, 400, 800, 1200, 1700), 60), "grain yard in Praga", 60)
        self.first_free("ChaffCyclone", around((20600, -13900), (0, 400, 800, 1300, 1800, 2300), WIND), "behind the grain store", 60)
        self.first_free("ChaffCyclone", around((17000, -21700), (0, 400, 800, 1300, 1800, 2300), WIND), "south of the seed vault", 60)
        gate, inner = FEAT["west_gate"]["at"], FEAT["inner_gate"]["at"]
        for at, why in ((gate, "main gate"), (gate, "main gate"), (inner, "inner gate"), (FEAT["battery"]["at"], "battery"), (FEAT["g_praga"]["at"], "Harvest post in Praga")):
            self.first_free("HarvestBanner", around(at, (900, 1200, 1500, 1900, 2300, 2800, 3400), CAMERA + 5, 0.9 if len(self.taken) % 2 else 2.4), why, 80)

    def run(self):
        for step in (self.hulls, self.wrecks, self.channels, self.island, self.praga, self.harvest, self.fill):
            try:
                step()
            except Exception:  # noqa: BLE001   one failing rule must not cost the others
                import traceback
                self.report["skipped"].append("%s FAILED: %s" % (step.__name__, traceback.format_exc()))
        self.report["coverage"] = coverage.report(self.report["placed"], getattr(self.w, "sees", None))
        self.report["total"] = sum(self.report["counts"].values())
        return self.report


def run(world, spawner=None, out=SAVED + "placed.json"):
    m = Map(world, spawner)
    report = Rules(m).run()
    report["removed"], report["things_seen"] = m.removed, len(m.things)
    with open(out, "w") as f:
        json.dump(report, f, indent=1)
    unreal.log("WARLRV placed %d %s, left out %d, removed %d" % (report["total"], report["counts"], len(report["skipped"]), m.removed))
    return report


def offline():
    from PIL import Image, ImageDraw
    w = Offline()
    report = Rules(w).run()
    with open(SAVED + "offline_plan.json", "w") as f:
        json.dump(report, f, indent=1)
    s = 0.022
    img = Image.new("RGB", (int(76000 * s), int(64000 * s)), (92, 84, 68))      # east to the right, north up
    d = ImageDraw.Draw(img)

    def px(x, y):
        return (y + 38000) * s, (32000 - x) * s
    for line in (WEST, EAST):
        d.line([px(*p) for p in line], fill=(30, 26, 32), width=int(1900 * s))
    for _n, poly in w.shapes:
        d.polygon([px(*p) for p in poly], fill=(70, 62, 56))
    for p in LAYOUT["paths"]:
        d.line([px(*q) for q in p["points"]], fill=(190, 180, 160) if p["kind"] == "road" else (150, 70, 60), width=max(1, int(p["width"] * s)))
    for q in report["placed"]:
        x, y = px(q["at"][0], q["at"][1])
        d.ellipse((x - 4, y - 4, x + 4, y + 4), fill=(255, 210, 60))
        d.text((x + 5, y - 6), q["label"][len(PREFIX):], fill=(255, 255, 255))
    img.save(SAVED + "test/offline_plan.jpg", quality=88)
    print("total", report["total"], report["counts"])
    for line in report["skipped"]:
        print("left out", line)
    print("without movement before the fillers", report["empty_before_fill"], "after", report["empty_after_fill"])
    for k, v in report["coverage"].items():
        print("coverage", k, json.dumps(v))


if __name__ == "__main__":
    offline()

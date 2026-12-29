"""Puts the fires, the smoke and the ground fog on the open Paris map.  run() can be repeated: it removes the PAR_ATMO_ actors and its own host tags first.

What is placed stands in atmo_spots.json: every fire and smoke with the house or heap it needs.  A house is found by its model, place and turn, never by its
label.  When one is missing or stands elsewhere, run() stops before it changes anything and names all of them.  Then run atmo_replan.py: it gives the lost ones
a new house and keeps all others.  A terrain build keeps the PAR_ATMO_ actors but makes the houses, and with them the host tags, new: run() is needed after each.
The rules of the first choice are below (plan(), used by atmo_preview.py and atmo_replan.py): FIRES is a wish (place, size, kinds of house); windows, wall
tops and heaps come from the mesh (Saved/Paris/atmo/mounts.json, made by atmo_dump.py and atmo_mounts.py; needed again when a model changed).
Smoke round the ruins is chosen by rule in smoke_plan(): spread, thinner near fighting ground, nothing in the bases.
The places of the living packages (PAR_LIVING_, PAR_LIV2_: awnings, shutters, lamps, flags) stay free: no flame within 3.5 m, no smoke source within 5 m.

plan() is plain python and also runs outside the editor (atmo_preview.py).
A fire, its light, its sound and its smoke column carry the tag SpotOf_PARATMO_<key>, the house SpotHost_PARATMO_<key>: URTSHostBoundSpotSubsystem ends them
when the house dies.  (No soot marks on the walls: the house Blueprints do not take decals.)  Ruin smoke has no host: it starts at most 2 m over the ground and goes on from the rubble of a dead house.  One that starts higher is "bound" in atmo_spots.json
and ends with its house by the same tags.
The fire actor (main flame, lights, sound) is also attached to the house and sinks with it, like the pieces of tie_to_houses.py."""
import json
import math
import os
import random

ROOT = "D:/UE5Projects/RTS_Survival/"
SAVED = ROOT + "Saved/Paris/atmo/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Atmosphere/"
LAYOUT = ROOT + "MapDesigner/ParisCoop/paris_A.layout.json"
PREFIX, FOLDER, KEY, LIVING = "PAR_ATMO_", "Paris/Atmosphere", "PARATMO_", ("PAR_LIVING_", "PAR_LIV2_")
WIND = (math.cos(math.radians(35.0)), math.sin(math.radians(35.0)))
SEED = 1945

# key, size, wish (x, y), kinds of house.  Big: a long burning roof edge, two windows, dark column.  Mid: a shorter edge, one window.  Small: a corner of a wall top, or the shop of an open shell.
FIRES = [
    ("GermainEast", "big", (-15230, 19200), ("F1",)),
    ("GermainShop", "small", (-11870, 21650), ("B1", "F2", "F1")),
    ("InvNorth", "mid", (-9340, 8900), ("F2C", "F3", "F3B")),
    ("QuaySouth", "mid", (-5350, 11200), ("F2B", "F2C", "F3B")),
    ("ChampsPalais", "big", (12700, 12100), ("F1", "F2")),
    ("ChampsArc", "mid", (15300, 10200), ("B1", "F1", "F2", "F3")),
    ("ChampsWest", "big", (16080, -11170), ("F1", "F2C")),
    ("Kleber", "mid", (8480, -14750), ("B1", "F3")),
    ("QuayNorth", "small", (7220, 6800), ("F3C", "F3")),
    ("TowerQuay", "small", (-7000, -10600), ("F1B", "F2C")),
    ("Motte", "small", (-10670, -15800), ("F3C", "F3B")),
    ("GermainWest", "big", (-16150, -13260), ("F1",)),
    ("SouthCorner", "mid", (-20300, -7200), ("C1", "F1")),
    ("NorthShell", "small", (19650, -2430), ("B1",)),
]
SIZE = {  # light: intensity, radius cm, colour;  sound: volume, pitch range, attenuation (heard to)
    "big": dict(light=(8.0, 1050.0, (1.0, 0.36, 0.08)), column="Column_Big", volume=0.95, pitch=(0.80, 0.90), att="big"),
    "mid": dict(light=(7.0, 800.0, (1.0, 0.38, 0.09)), column="Column_Mid", volume=0.75, pitch=(0.92, 1.04), att="mid"),
    "small": dict(light=(6.5, 620.0, (1.0, 0.41, 0.11)), column="Column_Thin", volume=0.6, pitch=(1.05, 1.18), att="small"),
}
PLUME = {  # how far the smoke stays readable: along the wind and up, cm, and its half width
    "Column_Big": (1300, 1300, 520), "Column_Mid": (1050, 950, 430), "Column_Thin": (650, 550, 250),
    "Heavy": (1350, 900, 650), "Shell": (805, 560, 360), "Wisp": (520, 480, 300),          # the torn smoke
}
STREET_SMOKE = 10
SMOKE_TARGET = {"Heavy": 6, "Shell": 22, "Wisp": 27}
SMOKE_APART = {"Heavy": 5200.0, "Shell": 2300.0, "Wisp": 1500.0}


# ---- places nobody's view may be taken ------------------------------------------------------------------------------------
def keep_clear(layout):
    """(x, y, radius cm, name) of the ground people fight, build or harvest on."""
    circles = []
    for f in layout["features"]:
        kind, (x, y) = f["kind"], f["at"]
        r = {"capture": f.get("radius", 0) + 500, "player_start": f.get("build_radius", 0) + 300, "enemy_base": f.get("radius", 0) - 500,
             "resource": 1100 if f.get("resource") == "metal" else 1500}.get(kind)
        if kind == "poi":
            r = f["radius"] + 600
        if kind == "bridge":
            a = math.radians(f.get("bearing", 0))
            for k in range(-5, 6):
                circles.append((x + k * 900 * math.cos(a), y + k * 900 * math.sin(a), f["width"] / 2 + 400, f["id"]))
        elif r:
            circles.append((x, y, r, f["id"]))
    return circles


def in_the_way(x, y, z, plume, circles, roads=(), road_part=1.0):
    """Name of the protected ground that this smoke covers, seen from the game camera.  The camera looks west and down, so height covers ground
    further west: 0.3 times the height at the bottom of the screen, 0.62 in the middle, 1.4 at the top.  roads: (points, half width), the ground
    under the plume may not be a road, for the first road_part of its way."""
    along, up, half = PLUME[plume]
    for k in range(6):
        s = k / 5.0
        height = z + up * math.sqrt(s)
        px, py = x + WIND[0] * along * s, y + WIND[1] * along * s
        for shift in (0.0, 0.35 * height, 0.7 * height, 1.05 * height, 1.4 * height):
            for cx, cy, r, name in circles:
                if shift > 0.7 * height and not name.startswith("crown"):
                    continue
                if math.hypot(px - cx, py - shift - cy) < r + half * (0.3 + 0.7 * s) * 0.6:
                    return name
        if s <= road_part and any(road_distance(px, py, points) < wide + 0.35 * half * (0.3 + 0.7 * s) for points, wide in roads):
            return "a road"
    return None


def road_distance(x, y, points):
    best = 1.0e9
    for (ax, ay), (bx, by) in zip(points, points[1:]):
        dx, dy = bx - ax, by - ay
        t = max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / max(dx * dx + dy * dy, 1.0)))
        best = min(best, math.hypot(x - ax - t * dx, y - ay - t * dy))
    return best


# ---- choice of house and place in it -----------------------------------------------------------------------------------------
def kind_of(ruin):
    return ruin["mesh"].replace("SM_ParisHaus_", "").split("_")[0]


def to_world(ruin, x, y, z):
    c, s, k = math.cos(math.radians(ruin["yaw"])), math.sin(math.radians(ruin["yaw"])), ruin["scale"]
    return ruin["x"] + k * (x * c - y * s), ruin["y"] + k * (x * s + y * c), ruin["z"] + k * z


def roof_edge(crest, count, step, rng):
    """`count` neighbouring places on the broken wall top, `step` cm apart: the stretch that is highest and not cut by a deep gap."""
    ys = sorted(crest)
    best = []
    for y0 in ys:
        row = [crest[min(ys, key=lambda y, t=y0 + k * step: abs(y - t))] for k in range(count)]
        if y0 + (count - 1) * step > ys[-1] + 10:
            break
        z = [c[1] for c in row]
        best.append((sum(z) / count - 1.5 * (max(z) - min(z)) + rng.uniform(0, 60), row))
    return max(best, key=lambda b: b[0])[1]


def fire_places(size, mounts, rng, taken, open_shell):
    """Local places of the flames: [(x, y, z, scale xyz)], the main one first; then the lights and the column.
    Both players look down from the east (camera yaw -90), so what shows is a burning wall top.  Windows are only added to it.
    open_shell: the ground floor can be looked into, there the small fire burns in the shop."""
    windows = [w for w in mounts["windows"] if w["side"] == "+X" and w["over"] > 0.6 and 80 <= w["w"] <= 220 and not taken(w)]
    crest = {c[0]: c for c in mounts["crest"]}
    if size == "small" and open_shell:
        w = rng.choice([w for w in windows if w["sill"] < 160 and w["w"] >= 130])
        return dict(flames=[(w["x"] - 45, w["y"], max(w["sill"] - 10, 25), (0.85, 0.85, 0.8)), (w["x"] - 120, w["y"] + rng.choice((-1, 1)) * 130, 45, (0.65, 0.65, 0.6))],
                    light=(w["x"] + 130, w["y"], w["sill"] + 130), column=(w["x"] - 30, w["y"], w["sill"] + w["h"] * 0.8))
    count, step, grow = {"big": (4, 215, 1.35), "mid": (3, 190, 1.1), "small": (2, 170, 0.85)}[size]
    edge = roof_edge(crest, count, step, rng)
    main = max(edge, key=lambda c: c[1])
    row = [main] + [c for c in edge if c is not main]
    flames = [(c[2] - 45, c[0], c[1] - 25, tuple(grow * f * q for q in (1.0, 1.0, 1.05))) for c, f in zip(row, [1.0] + [rng.uniform(0.68, 0.95) for _ in row])]
    high = [w for w in windows if w["sill"] > 350]
    high.sort(key=lambda w: abs(w["y"] - main[0]) + abs(w["sill"] + w["h"] - main[1]) * 0.7)
    for w, f in zip(high, {"big": (0.85, 0.7), "mid": (0.8,), "small": ()}[size]):
        flames.append((w["x"] - 12, w["y"], w["sill"] + 5, (grow * f * 0.9, grow * f * 0.9, grow * f)))
    middle = sum(c[0] for c in edge) / len(edge)
    return dict(flames=flames, light=(main[2] + 170, middle, main[1] + 40), column=(main[2] - 25, middle, main[1] - 20),
                inside=(main[2] - 230, middle, main[1] + 170) if size == "big" else None)


def fire_plan(ruins, mounts, circles, busy, report):
    fires, used = [], set()
    for key, size, wish, kinds in FIRES:
        for r in sorted(ruins, key=lambda r: math.hypot(r["x"] - wish[0], r["y"] - wish[1])):
            far = math.hypot(r["x"] - wish[0], r["y"] - wish[1])
            if far > 2600.0:
                report.append("fire %s: no fitting house within 26 m" % key)
                break
            if kind_of(r) not in kinds or r["label"] in used:
                continue

            def taken(w, r=r):
                at = to_world(r, w["x"], w["y"], w["sill"] + w["h"] / 2)
                return any(math.dist(at, b) < 350.0 for b in busy)
            rng = random.Random("%d%s" % (SEED, key))
            try:
                place = fire_places(size, mounts[r["mesh"]], rng, taken, key == "GermainShop")
            except (IndexError, ValueError):
                report.append("fire %s: %s has no free window for it" % (key, r["label"]))
                continue
            cx, cy, cz = to_world(r, *place["column"])
            thing = in_the_way(cx, cy, cz - r["z"], SIZE[size]["column"], circles)
            if thing:
                report.append("fire %s: %s would smoke over %s" % (key, r["label"], thing))
                continue
            used.add(r["label"])
            fires.append(dict(key=key, size=size, host=r["label"], house=r["mesh"], at=[round(r["x"]), round(r["y"]), round(r["z"])], yaw=r["yaw"], off_wish=round(far),
                              flames=[[*to_world(r, *f[:3]), f[3]] for f in place["flames"]], light=to_world(r, *place["light"]), column=[cx, cy, cz],
                              inside=to_world(r, *place["inside"]) if place.get("inside") else None, pitch=rng.uniform(*SIZE[size]["pitch"])))
            break
    return fires


def smoke_plan(ruins, mounts, fires, circles, roads, busy, report, seen):
    """Smoke starts on heaps inside and before the ruins, at the height the heap really has.  Heavier kinds need bigger ruins."""
    rng, spots = random.Random(SEED), []
    fits = {"Heavy": ("B1", "B2", "C1"), "Shell": ("B1", "B2", "B3", "C2", "F2B", "F3", "F3B", "F3C", "Y1"), 
            "Wisp": ("F2", "F2B", "F5", "F6", "F7", "F8", "P1", "P2", "Heap", "F3C", "F1", "F4")}
    for kind, target, street in (("Heavy", SMOKE_TARGET["Heavy"], False), ("Shell", SMOKE_TARGET["Shell"], False), ("Wisp", SMOKE_TARGET["Wisp"], False), ("Shell", STREET_SMOKE, True)):
        pool = [r for r in ruins if kind_of(r) in fits[kind] + (("F1", "F2", "F4") if street else ())]
        rng.shuffle(pool)
        if street:                                              # a second round for the ruins along the streets, where the players are; it may reach over the pavement
            pool = [r for r in pool if min(road_distance(r["x"], r["y"], points) - wide for points, wide in roads) < 1500.0]
        placed, hidden = [], 0
        for r in pool:
            if len(placed) >= target:
                break
            heaps = [t for t in mounts[r["mesh"]]["tops"] if t["z"] < 260]
            if heaps:
                t = max(heaps, key=lambda q: q["m2"])
                local = (t["x"], t["y"], t["z"] * 0.8)
            elif kind == "Wisp":
                local = (mounts[r["mesh"]]["low"][0] * 0.4, rng.uniform(-200, 200), 15.0)
            else:
                continue
            x, y, z = to_world(r, *local)
            if abs(x) > 23500 or abs(y) > 35000 or any(math.hypot(x - b[0], y - b[1]) < 500.0 for b in busy):
                continue
            if any(math.hypot(x - s["x"], y - s["y"]) < (SMOKE_APART[kind] if s["kind"] == kind and not street else 1300.0) for s in spots):
                continue
            if any(math.hypot(x - f["column"][0], y - f["column"][1]) < 1700.0 for f in fires) or in_the_way(x, y, z - r["z"], kind, circles, roads if kind != "Wisp" else (), 0.35 if street else 1.0):
                continue
            if not seen(x, y, z + PLUME[kind][1] * 0.45):
                hidden += 1
                continue
            row = dict(kind=kind, x=x, y=y, z=z, by=r["label"], scale=round(rng.uniform(0.85, 1.2), 2))
            placed.append(row)
            spots.append(row)
        if len(placed) < target:
            report.append("smoke %s: only %d of %d places" % (kind + (" at the streets" if street else ""), len(placed), target))
        if hidden:
            report.append("smoke %s: %d places left out, a wall hides them from the game camera" % (kind, hidden))
    return spots


def plan(ruins, mounts, layout, busy=(), area=None, seen=lambda x, y, z: True):
    """ruins: dicts label, mesh, x, y, z, yaw, scale.  busy: places of the living package.  area (x0, x1, y0, y1) keeps only what lies inside.
    seen(x, y, z): the game camera can see that point (only the editor knows)."""
    report, circles = [], keep_clear(layout)
    fires = fire_plan(ruins, mounts, circles, busy, report)
    smoke = smoke_plan(ruins, mounts, fires, circles, [(p["points"], p["width"] / 2) for p in layout["paths"]], busy, report, seen)
    if area:
        inside = lambda x, y: area[0] <= x <= area[1] and area[2] <= y <= area[3]      # noqa: E731
        fires, smoke = [f for f in fires if inside(*f["at"][:2])], [s for s in smoke if inside(s["x"], s["y"])]
    return dict(fires=fires, smoke=smoke, report=report)


# ---- the houses that atmo_spots.json needs ----------------------------------------------------------------------------------------
STRAY, STRAY_TURN = 30.0, 2.0                                  # cm and degrees a house may stand beside its planned place


def turn_between(a, b):
    return abs((a - b + 180.0) % 360.0 - 180.0)


def match_hosts(spots, ruins):
    """(name -> the real house of that spot, list of problems).  Model, place and turn must fit; the label does not count."""
    found, wrong = {}, []
    for s in spots["fires"] + spots["smoke"]:
        name, h = s.get("key") or s["name"], s["host"]
        same = [r for r in ruins if r["mesh"] == h["mesh"] and r["back"] == h["back"]]
        best = min(same, key=lambda r: math.dist((r["x"], r["y"], r["z"]), h["at"]) + turn_between(r["yaw"], h["yaw"]), default=None)
        what = "%s needs %s%s at %.0f %.0f %.0f" % (name, "the fixed wall " if h["back"] else "", h["mesh"].replace("SM_ParisHaus_", ""), *h["at"])
        off = math.dist((best["x"], best["y"], best["z"]), h["at"]) if best else 1.0e9
        if off > 600.0:
            wrong.append(what + ": MISSING")
        elif off > STRAY or turn_between(best["yaw"], h["yaw"]) > STRAY_TURN or abs(best["scale"] - h["scale"]) > 0.02:
            wrong.append(what + ": MOVED by %.0f cm, turned by %.1f degrees, size %.2f instead of %.2f" % (off, turn_between(best["yaw"], h["yaw"]), best["scale"], h["scale"]))
        else:
            found[name] = best
    return found, wrong


def with_host(h, r, at):
    """A planned place, moved along with its house by the few centimetres it stands beside the plan."""
    t = math.radians(r["yaw"] - h["yaw"])
    dx, dy = at[0] - h["at"][0], at[1] - h["at"][1]
    return [r["x"] + dx * math.cos(t) - dy * math.sin(t), r["y"] + dx * math.sin(t) + dy * math.cos(t), at[2] + r["z"] - h["at"][2]]


def from_spots(spots, found):
    """The placement in the form run() and the other scripts read."""
    fires, smoke = [], []
    for f in spots["fires"]:
        h, r = f["host"], found[f["key"]]
        go = lambda at, h=h, r=r: with_host(h, r, at)          # noqa: E731
        fires.append(dict(key=f["key"], size=f["size"], host=r["label"], house=r["mesh"], at=[round(r[k]) for k in "xyz"], yaw=r["yaw"], flames=[[*go(q[:3]), q[3]] for q in f["flames"]],
                          light=go(f["light"]), column=go(f["column"]), inside=go(f["inside"]) if f["inside"] else None, pitch=f["pitch"]))
    for s in spots["smoke"]:
        r = found[s["name"]]
        x, y, z = with_host(s["host"], r, s["at"])
        smoke.append(dict(name=s["name"], kind=s["kind"], x=x, y=y, z=z, by=r["label"], scale=s["scale"], bound=s["bound"]))
    return fires, smoke


# ---- editor ----------------------------------------------------------------------------------------------------------------
def smokes_wanted():
    """How many smokes the list has: the checks after placing count against it."""
    return len(json.load(open(os.path.dirname(os.path.abspath(__file__)) + "/atmo_spots.json"))["smoke"])


def run(area=None):
    import unreal
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    removed, ruins, by_label, busy, old, tagged = 0, [], {}, [], [], []
    for a in sub.get_all_level_actors():
        label = a.get_actor_label()
        if label.startswith(PREFIX):
            old.append(a)
            continue
        if label.startswith(LIVING):
            p = a.get_actor_location()
            busy.append((p.x, p.y, p.z))
        if any(str(t).startswith("SpotHost_" + KEY) for t in a.tags):
            tagged.append(a)
        name = a.get_class().get_name()
        if label.startswith("BACK_"):                          # the fixed walls are instances of one actor
            for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
                mesh = c.get_editor_property("static_mesh")
                for i in range(c.get_instance_count() if mesh else 0):
                    t = c.get_instance_transform(i, True)
                    t = t[-1] if isinstance(t, tuple) else t
                    ruins.append(dict(label="%s[%d]" % (label, i), mesh=mesh.get_name(), x=t.translation.x, y=t.translation.y, z=t.translation.z, yaw=t.rotation.rotator().yaw, scale=t.scale3d.x, back=True))
        if name.startswith("BP_ParisHaus_") or name.startswith("BP_ParisHeap_"):
            for c in a.get_components_by_class(unreal.StaticMeshComponent):
                mesh = c.get_editor_property("static_mesh")
                if mesh and mesh.get_name().startswith("SM_ParisHaus_"):
                    t = c.get_world_transform()
                    ruins.append(dict(label=label, mesh=mesh.get_name(), x=t.translation.x, y=t.translation.y, z=t.translation.z, yaw=t.rotation.rotator().yaw, scale=t.scale3d.x, back=False))
                    by_label[label] = a
                    break
    ruins.sort(key=lambda r: r["label"])
    spots = json.load(open(os.path.dirname(os.path.abspath(__file__)) + "/atmo_spots.json"))
    found, wrong = match_hosts(spots, ruins)
    if wrong:                                                  # nothing is changed yet
        raise RuntimeError("PARATMO STOP: %d of %d fires and smokes have no house where the plan (%s) needs it. Nothing was placed. Run atmo_replan.py for the new houses.\n%s" % (
            len(wrong), len(spots["fires"]) + len(spots["smoke"]), spots["made_for"], "\n".join("PARATMO STOP: " + w for w in wrong)))
    for a in old:
        sub.destroy_actor(a)
        removed += 1
    for a in tagged:
        a.set_editor_property("tags", [t for t in a.tags if not str(t).startswith("SpotHost_" + KEY)])
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()

    def seen(x, y, z):
        """A line towards the game camera (58 degrees down, looking west) that no wall stops."""
        start = unreal.Vector(x, y, z)
        end = unreal.Vector(x, y + 2650.0, z + 4240.0)
        return unreal.SystemLibrary.line_trace_single(world, start, end, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True) is None
    x, y = ruins[0]["x"], ruins[0]["y"]
    if seen(x, y, ruins[0]["z"] - 3000.0):                 # from under the ground everything must be hidden
        unreal.log_warning("PARATMO the view test does not work here (no collision loaded): smoke places are not checked for walls")
    fires, smoke = from_spots(spots, found)
    if area:
        inside = lambda x, y: area[0] <= x <= area[1] and area[2] <= y <= area[3]      # noqa: E731
        fires, smoke = [f for f in fires if inside(*f["at"][:2])], [s for s in smoke if inside(s["x"], s["y"])]
    report = ["%s: a wall hides it from the game camera" % s["name"] for s in smoke if not seen(s["x"], s["y"], s["z"] + PLUME[s["kind"]][1] * 0.45)]
    report += ["%s: a living thing stands %.1f m from it" % (s["name"], near / 100) for s in smoke for near in [min([math.hypot(s["x"] - b[0], s["y"] - b[1]) for b in busy] or [1.0e9])] if near < 500.0]
    report += ["%s: a living thing stands %.1f m from a flame" % (f["key"], near / 100) for f in fires for near in [min([math.dist(q[:3], b) for q in f["flames"] for b in busy] or [1.0e9])] if near < 350.0]
    result = dict(fires=fires, smoke=smoke, report=report)
    count = {}

    def put(cls, name, x, y, z, folder, yaw=0.0, key=None):
        actor = sub.spawn_actor_from_class(cls, unreal.Vector(x, y, z), unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
        actor.set_actor_label(PREFIX + name)
        actor.set_folder_path(FOLDER + "/" + folder)
        if key:
            actor.set_editor_property("tags", ["SpotOf_" + KEY + key])
        count[folder] = count.get(folder, 0) + 1
        return actor

    def quiet(c):
        c.set_collision_profile_name("NoCollision")
        if isinstance(c, unreal.StaticMeshComponent):          # else a saved mesh comes back with the collision of its asset (seen on Berlin)
            c.set_editor_property("use_default_collision", False)
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        for k, v in (("can_ever_affect_navigation", False), ("cast_shadow", False), ("generate_overlap_events", False)):
            c.set_editor_property(k, v)

    def fog(level, order):
        """One cloth of the ground fog; its mesh is made in world coordinates (atmo_fog_gen.py), so it stands at zero."""
        mesh = unreal.load_asset(HOME + "SM_ParisAtmo_Fog_" + level)
        if mesh is None:
            raise RuntimeError("fog mesh missing: run atmo_fog_gen.py, then atmo_build.py only=fog")
        actor = put(unreal.StaticMeshActor, "Fog_" + level, 0.0, 0.0, 0.0, "Fog")
        c = actor.static_mesh_component
        c.set_static_mesh(mesh)
        c.set_material(0, unreal.load_asset(HOME + "MI_ParisAtmo_Fog_" + level))
        quiet(c)
        for k, v in (("translucency_sort_priority", order), ("receives_decals", False), ("affect_distance_field_lighting", False), ("affect_dynamic_indirect_lighting", False),
                     ("visible_in_ray_tracing", False)):
            c.set_editor_property(k, v)

    def effect(system, name, x, y, z, scale, folder, key=None):
        actor = put(unreal.NiagaraActor, name, x, y, z, folder, key=key)
        c = actor.get_component_by_class(unreal.NiagaraComponent)
        c.set_asset(unreal.load_asset(HOME + "NS_ParisAtmo_" + system))
        quiet(c)
        actor.set_actor_scale3d(unreal.Vector(*scale))
        return actor

    def lamp(c, light, strength=1.0, reach=1.0):
        intensity, radius, colour = light
        c.set_intensity(intensity * strength)
        c.set_attenuation_radius(radius * reach)
        c.set_light_color(unreal.LinearColor(*colour, 1.0))
    fire_class = unreal.EditorAssetLibrary.load_blueprint_class(HOME + "BP_PAR_ATMO_Fire")
    att = {"big": "/Game/RTS_Survival/Sounds/Settings/Ambience/Att_BerlinSpot", "mid": HOME + "Att_ParisAtmo_Fire", "small": HOME + "Att_ParisAtmo_FireSmall"}
    att = {k: unreal.load_asset(v) for k, v in att.items()}
    voices = unreal.load_asset(HOME + "SC_ParisAtmo_Fire")
    flame_light = [unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/Berlin/Atmosphere/MI_LF_BerlinAtmo_Flame_%d" % i) for i in range(6)]
    if None in [fire_class, voices, *att.values(), *flame_light]:
        raise RuntimeError("assets missing: run atmo_build.py")
    for i, f in enumerate(result["fires"]):
        key, size = f["key"], SIZE[f["size"]]
        host = by_label[f["host"]]
        host.set_editor_property("tags", list(host.tags) + ["SpotHost_" + KEY + key])
        x, y, z, scale = f["flames"][0]
        actor = put(fire_class, "Fire_" + key, x, y, z, "Fires", key=key)

        def part(name):
            """Every change of a Blueprint actor can make its components new: always take the living one, or the value is lost (it was, for sound and flicker)."""
            return next(c for c in actor.get_components_by_class(unreal.SceneComponent) if c.get_name() == name)
        actor.set_editor_property("SoundVolume", size["volume"])
        wanted = [("Fire", "relative_scale3d", unreal.Vector(*scale)), ("FireLight", "relative_location", unreal.Vector(f["light"][0] - x, f["light"][1] - y, f["light"][2] - z)),
                  ("FireLight", "light_function_material", flame_light[i % 6]), ("Sound", "attenuation_settings", att[size["att"]]),
                  ("Sound", "concurrency_set", [voices]), ("Sound", "pitch_multiplier", f["pitch"])]
        for name, prop, value in wanted:
            part(name).set_editor_property(prop, value)
        lamp(part("FireLight"), size["light"])
        for name, prop, value in wanted:
            now = part(name).get_editor_property(prop)
            good = list(now) == value if isinstance(value, list) else abs(now - value) < 0.001 if isinstance(value, float) else now.is_near_equal(value, 0.01) if isinstance(value, unreal.Vector) else now == value
            if not good:
                raise RuntimeError("%s of %s did not stay: %s, wanted %s" % (prop, key, now, value))
        actor.attach_to_actor(host, "", unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD, False)      # the glow sinks with the house
        for k, (x, y, z, scale) in enumerate(f["flames"][1:]):
            effect("Flames", "Flame_%s_%d" % (key, k), x, y, z, scale, "Fires", key)
        effect(size["column"], "Column_" + key, *f["column"], (1, 1, 1), "Fires", key)
        if f["inside"]:
            inside = put(unreal.PointLight, "Inside_" + key, *f["inside"], "Fires", key=key)
            c = inside.light_component
            c.set_mobility(unreal.ComponentMobility.MOVABLE)
            for p in ("intensity_units", "use_inverse_squared_falloff", "light_falloff_exponent", "cast_shadows", "affect_translucent_lighting", "indirect_lighting_intensity",
                      "volumetric_scattering_intensity", "specular_scale", "source_radius", "disabled_brightness", "max_draw_distance", "max_distance_fade_range"):
                c.set_editor_property(p, part("FireLight").get_editor_property(p))
            c.set_light_function_material(flame_light[(i + 3) % 6])
            lamp(c, size["light"], 0.8, 0.75)
            inside.attach_to_actor(host, "", unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD, False)
    for s in result["smoke"]:
        if s["bound"]:                                          # this house can be destroyed: its smoke ends with it
            by_label[s["by"]].set_editor_property("tags", list(by_label[s["by"]].tags) + ["SpotHost_" + KEY + s["name"]])
        effect("Smoulder_" + s["kind"], s["name"], s["x"], s["y"], s["z"], (s["scale"],) * 3, "Smoke", s["name"] if s["bound"] else None)
    if not area:
        fog("Low", -20)                                         # drawn under every other effect
        fog("High", -19)
    result.update(removed=removed, count=count, ruins=len(ruins), living=len(busy))
    json.dump(result, open(SAVED + "placed%s.json" % ("_area" if area else ""), "w"), indent=1)
    unreal.log_warning("PARATMO placed %s removed %d ruins %d living %d fires %d smoke %d report %s" % (
        count, removed, len(ruins), len(busy), len(result["fires"]), len(result["smoke"]), result["report"]))
    return result

"""Places the quay walls, stairs, infantry strip, sludge sheets and loose things of the Paris Seine from seine_line.py.
Saved/Paris/seine/place.py calls run(world); it only spawns (prefix PAR_SEINEKIT_) and never saves.

    python place_kit.py         # layout check without the editor: counts, clear distances, a top-down picture
"""
import json
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import seine_line as SL  # noqa: E402

HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Seine/Meshes/"
exec(open(os.path.dirname(os.path.abspath(__file__)) + "/ps_assets.py").read())        # PROFILES
SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisSeine/"
PREFIX = "PAR_SEINEKIT_"
SUB = None                  # req/no_viewport.py puts its own spawner here
PIECE, STEP = 1200.0, 800.0
CROSSINGS = (((-3850.0, -20000.0), 7.0, 880.0), ((-140.0, 25000.0), 5.0, 620.0), ((600.0, -4400.0), 7.0, 1150.0))   # bridges, wreck: half width
METRO = (12200.0, 13800.0)
# mesh, map Y, offset north of the centre line, yaw against the river, pitch, roll, z over the bed, half length for the clearance
PROPS = [
    ("Barge_Bow", 7300, 1750, 9, 2.5, 5, -45, 0), ("Barge_Stern", 7390, 1745, 176, 3.0, -3, -45, 0),
    ("ExcursionBoat", 18300, -1750, 12, 2, 13, -50, 0), ("MetroCar", -18650, -1500, 37, -4, 13, -45, 0),
    ("Anchor", 9900, 1150, 60, 0, 0, -5, 0), ("Anchor", -15300, -1900, 200, 0, 8, -10, 0), ("Anchor", 20600, 1500, 120, 0, 0, -8, 0),
    ("Trunk_A", 11200, -1500, 20, 0, 0, -10, 0), ("Trunk_B", 16000, 1600, 75, 0, 20, -5, 0), ("Trunk_A", 3900, -1900, 100, 0, 30, -15, 0),
    ("Trunk_B", -8300, 1900, 30, 0, 0, -10, 0), ("Trunk_A", -16200, -2300, -25, 0, 60, -10, 0), ("Trunk_B", -24300, 1800, 140, 0, 0, -5, 0),
    ("Trunk_A", 26800, -1200, 10, 0, 10, -15, 0), ("Trunk_B", -29800, -900, 50, 0, 0, -10, 0),
]


def _walk(pts, step, fit=True):
    """Points every `step` cm along a polyline: [(x, y, yaw of the direction, scale)], centres of the pieces."""
    acc = [0.0]
    for a, b in zip(pts, pts[1:]):
        acc.append(acc[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
    n = max(1, round(acc[-1] / step))
    size = acc[-1] / n if fit else step

    def at(s):
        s = min(max(s, 0.0), acc[-1])
        i = next(k for k in range(len(acc) - 1) if s <= acc[k + 1] + 1e-6)
        t = (s - acc[i]) / max(1e-6, acc[i + 1] - acc[i])
        return pts[i][0] + (pts[i + 1][0] - pts[i][0]) * t, pts[i][1] + (pts[i + 1][1] - pts[i][1]) * t
    out = []
    for k in range(n):
        a, b = at(k * size), at((k + 1) * size)
        out.append(((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])), math.hypot(b[0] - a[0], b[1] - a[1]) / step))
    return out


def _crossing(x, y, extra=0.0):
    """True when the point lies under a bridge or the wreck lane."""
    for (cx, cy), yaw, half in CROSSINGS:
        a = math.radians(yaw)
        if abs(-(x - cx) * math.sin(a) + (y - cy) * math.cos(a)) < half + extra:
            return True
    return False


def layout():
    """[dict(mesh, label, at, rot (pitch, yaw, roll), scale)] in map centimetres."""
    out, r = [], random.Random(76)
    stairs = SL.stairs()

    def put(mesh, label, x, y, z, yaw, pitch=0.0, roll=0.0, scale=(1, 1, 1)):
        out.append({"mesh": "SM_PSeine_" + mesh, "label": PREFIX + label, "at": (x, y, z), "rot": (pitch, yaw, roll), "scale": scale})
    for side, tag in ((1, "N"), (-1, "S")):
        pts = [(p[0], p[1]) for p in SL.FACE[side]]
        if side < 0:
            pts = pts[::-1]                                     # local +y runs east on the south wall, west on the north wall
        pieces, last, since = _walk(pts, PIECE), "", 9
        for k, (x, y, d, s) in enumerate(pieces):
            yaw, z = d - 90.0, 0.0
            stair = any(v["side"] == side and math.hypot(v["top"][0] - x, v["top"][1] - y) < 950 for v in stairs.values())
            cross = _crossing(x, y, 650)
            plain = stair or cross or (side < 0 and METRO[0] - 650 < y < METRO[1] + 650)
            if plain:
                kind = "Quay_Plain"
                z = -13.0 if cross else 0.0                      # the decks lie over the wall there
            elif since > 6 and r.random() < .30 and not any(math.hypot(q["at"][0] - x, q["at"][1] - y) < 2600 for q in out if "Stairs" in q["mesh"]):
                kind, since = "Quay_Broken", 0
            else:
                kind = r.choice([v for v in ("Quay_A", "Quay_A", "Quay_B", "Quay_C", "Quay_C", "Quay_Plain") if v != last])
            since += 1
            last = kind
            put(kind, "Quay_%s_%02d" % (tag, k), x, y, z, yaw, scale=(1, s, 1))
        for k, i in (("E", 0), ("W", -1)):
            x, y = pts[i]
            put("Quay_End", "End_%s_%s" % (tag, k), x, y, 0, pieces[i][2] - 90.0)
    for n, (pid, s) in enumerate(stairs.items()):
        put("Stairs_B" if pid in ("st_e_n", "st_w_s") else "Stairs_A", "Stairs_" + pid, s["top"][0], s["top"][1], 0, s["yaw"])
    last = ""
    main = SL.strip()                                            # drawn 2.6 m past both ends, so the end stairs join it
    ends = [(a[0] + (a[0] - b[0]) / math.hypot(a[0] - b[0], a[1] - b[1]) * 260, a[1] + (a[1] - b[1]) / math.hypot(a[0] - b[0], a[1] - b[1]) * 260)
            for a, b in ((main[0], main[2]), (main[-1], main[-3]))]
    runs = [("Strip", [ends[0]] + main + [ends[1]])]
    for pid, s in stairs.items():                                # from the foot of the stair to the edge of the strip
        (fx, fy), (cx, cy) = s["link"]
        t = 1 - 215.0 / math.hypot(cx - fx, cy - fy)
        runs.append(("Link_" + pid, [(fx, fy), (fx + (cx - fx) * t, fy + (cy - fy) * t)]))
    for name, pts in runs:
        steps = _walk(pts, STEP)
        for k, (x, y, yaw, s) in enumerate(steps):
            join = name != "Strip" and k == len(steps) - 1       # rubble where a stair path slides under the strip
            kind = "Strip_Rubble" if join or _crossing(x, y, 200) else r.choice([v for v in ("Strip_Duck", "Strip_Duck", "Strip_Planks", "Strip_Mixed", "Strip_Rubble") if v != last or v == "Strip_Duck"])
            last = kind
            put(kind, "%s_%02d" % (name, k), x, y, SL.BED_Z - (3 if name != "Strip" else 0), yaw + r.choice((0, 180)), scale=(s, 1, 1))
    for name, p in sorted(json.load(open(SRC + "sludge_pivots.json")).items()):
        put(name[len("SM_PSeine_"):], name[len("SM_PSeine_"):], p[0], p[1], p[2], 0)
    for n, (mesh, y, off, yaw, pitch, roll, z, _) in enumerate(PROPS):
        cx, cy, a = SL.at_y(y)
        c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
        put(mesh, "%s_%d" % (mesh, n), cx + c * off, cy + s * off, SL.BED_Z + z, a + 90 + yaw, pitch, roll)
    return out


def check():
    """Distance of every loose thing from the infantry's 5 m lane."""
    info = json.load(open(SRC + "meshes.json"))
    lanes = [(p, q) for p, q in zip(SL.strip(), SL.strip()[1:])] + [s["link"] for s in SL.stairs().values()]
    items, bad = layout(), 0
    for it in items:
        if not any(k in it["mesh"] for k in ("Barge", "Boat", "Metro", "Anchor", "Trunk")):
            continue
        lo, hi, a = info[it["mesh"]]["min"], info[it["mesh"]]["max"], math.radians(it["rot"][1])
        best = 1e9
        for u in (0, .25, .5, .75, 1):
            for v in (0, .5, 1):
                lx, ly = lo[0] + (hi[0] - lo[0]) * u, lo[1] + (hi[1] - lo[1]) * v
                x, y = it["at"][0] + lx * math.cos(a) - ly * math.sin(a), it["at"][1] + lx * math.sin(a) + ly * math.cos(a)
                for p, q in lanes:
                    d2 = (q[0] - p[0]) ** 2 + (q[1] - p[1]) ** 2 or 1
                    t = max(0, min(1, ((x - p[0]) * (q[0] - p[0]) + (y - p[1]) * (q[1] - p[1])) / d2))
                    best = min(best, math.hypot(x - p[0] - t * (q[0] - p[0]), y - p[1] - t * (q[1] - p[1])))
        ok = best > 330
        bad += not ok
        print("%-28s %6.0f cm from the lane centre%s" % (it["label"][len(PREFIX):], best, "" if ok else "  TOO CLOSE"))
    kinds = {}
    for it in items:
        kinds[it["mesh"]] = kinds.get(it["mesh"], 0) + 1
    print(len(items), "actors", kinds, "too close:", bad)


def run(world=None):
    import unreal
    sub = SUB or unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for actor in sub.get_all_level_actors():
        if actor.get_actor_label().startswith(PREFIX):
            sub.destroy_actor(actor)
    meshes, count = {}, 0
    for it in layout():
        mesh = meshes.get(it["mesh"]) or unreal.load_asset(HOME + it["mesh"])
        if mesh is None:
            raise RuntimeError("missing mesh " + it["mesh"])
        meshes[it["mesh"]] = mesh
        p, y, r = it["rot"]
        actor = sub.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*it["at"]), unreal.Rotator(pitch=p, yaw=y, roll=r))
        comp = actor.static_mesh_component
        comp.set_static_mesh(mesh)
        profile = "NoCollision" if "Sludge" in it["mesh"] else PROFILES.get(it["mesh"], "BlockAll")
        comp.set_collision_profile_name(profile)
        comp.set_editor_property("can_ever_affect_navigation", profile != "NoCollision")
        comp.set_mobility(unreal.ComponentMobility.STATIC)
        actor.set_actor_scale3d(unreal.Vector(*it["scale"]))
        if "Sludge" in it["mesh"]:
            comp.set_editor_property("cast_shadow", False)
        actor.set_actor_label(it["label"])
        actor.set_folder_path("Paris/Packages/seine")
        count += 1
    return "%d actors" % count


if __name__ == "__main__":
    check()

"""Searches the open menu map for battle arenas at the Berlin sites. Prints the best candidates per site as JSON lines
(prefix ARENA_CANDIDATE) and writes Saved/MenuBerlin/arena_candidates.json.

An arena candidate is a centre, a yaw (German line -> Soviet line) and a settings preset. Score: the share of its unit
slots (every rank, opening and reinforcement depth, the five lateral slots, pits) that lie on the heavy tank navmesh
(squad slots: the character navmesh) with nothing built standing on them, and both line centres joined by a medium
tank path not much longer than the straight line. Mirrors ARTSMenuBattleArena::GetSlotLocation."""
import json
import math
import unreal

SUBSYSTEM = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
WORLD = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
NAVS = {a.get_actor_label().split("-")[-1]: a for a in SUBSYSTEM.get_all_level_actors()
        if a.get_class().get_name() == "RecastNavMesh"}
PLAY_X, PLAY_Y = 24500.0, 48500.0

# Presets: city streets keep the lines close and narrow; the open park and squares take wider lines.
PRESETS = {
    "street": dict(line_separation=5500.0, slot_spacing=1700.0, rank_spacing=1100.0, approach_distance=2400.0,
                   reinforcement_depth=1800.0),
    "square": dict(line_separation=7000.0, slot_spacing=2300.0, rank_spacing=1300.0, approach_distance=2800.0,
                   reinforcement_depth=2200.0),
}

# site: region, preset, search window (x0, x1, y0, y1), allowed yaws (None = every 15 degrees).
SITES = {
    "Reichstag_East": ("Reichstag", "square", (2000, 16000, -13000, -3000), None),
    "Reichstag_South": ("Reichstag", "square", (-4000, 4000, -24000, -9000), None),
    "Tiergarten_Boulevard": ("Tiergarten", "square", (-6000, 2000, -38000, -22000), None),
    "Tiergarten_Woods": ("Tiergarten", "square", (-12000, -3000, -28000, -12000), None),
    "Friedrichshain_Crater": ("Friedrichshain", "square", (12000, 23000, 38000, 47500), None),
    "Friedrichshain_Ruins": ("Friedrichshain", "street", (3000, 16000, 36000, 47500), None),
    "Streets_Alexanderplatz": ("Streets", "square", (7000, 15000, 22000, 31000), None),
    "Streets_CentralLane": ("Streets", "street", (2000, 10000, 3000, 16000), None),
    "Streets_NorthLane": ("Streets", "street", (14000, 20000, 9000, 24000), None),
    "Streets_SouthLane": ("Streets", "street", (-12000, -2000, 0, 20000), None),
}
STEP = 1500.0


def project(point, nav, extent=250.0):
    return unreal.NavigationSystemV1.project_point_to_navigation(
        WORLD, unreal.Vector(point[0], point[1], 300.0), NAVS[nav], None, unreal.Vector(extent, extent, 1500.0))


def built_over(point, ground_z):
    """True when a building, ruin, wall or prop with collision stands on the slot."""
    actors = unreal.SystemLibrary.box_overlap_actors(
        WORLD, unreal.Vector(point[0], point[1], ground_z + 300.0), unreal.Vector(300.0, 300.0, 180.0),
        [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY2], None, [])
    for actor in actors or []:
        name = actor.get_class().get_name()
        if "Landscape" in name or "Decal" in name or "NavBlocker" in name or "Volume" in name:
            continue
        return True
    return False


def slots(centre, yaw, p):
    fwd = (math.cos(math.radians(yaw)), math.sin(math.radians(yaw)))
    right = (-fwd[1], fwd[0])
    out = []
    for side, sign in (("German", -1.0), ("Soviet", 1.0)):
        line = (centre[0] + fwd[0] * p["line_separation"] * 0.5 * sign,
                centre[1] + fwd[1] * p["line_separation"] * 0.5 * sign)
        away = (fwd[0] * sign, fwd[1] * sign)
        for kind, rank in (("Vehicle", 0.0), ("Squad", p["rank_spacing"]), ("Pit", -p["rank_spacing"] * 0.4)):
            depths = [0.0] if kind == "Pit" else [0.0, p["approach_distance"], p["reinforcement_depth"],
                                                   p["reinforcement_depth"] + 500.0]
            for index in range(5):
                lateral_slot = 0.0 if index == 0 else (1.0 if index % 2 == 1 else -1.0) * ((index + 1) // 2)
                if kind == "Pit" and index > 2:
                    continue
                lateral = ((lateral_slot * 1.7 + 0.5) if kind == "Pit" else lateral_slot) * p["slot_spacing"]
                for depth in depths:
                    d = rank + depth
                    out.append((side, kind, (line[0] + away[0] * d + right[0] * lateral,
                                             line[1] + away[1] * d + right[1] * lateral)))
    return out


def score(centre, yaw, p):
    points = slots(centre, yaw, p)
    good = 0
    for side, kind, pt in points:
        if abs(pt[0]) > PLAY_X or abs(pt[1]) > PLAY_Y:
            continue
        nav = project(pt, "Character" if kind == "Squad" else "HeavyTank")
        if nav is None or built_over(pt, nav.z):
            continue
        good += 1
    share = good / float(len(points))
    if share < 0.6:
        return share, None
    fwd = (math.cos(math.radians(yaw)), math.sin(math.radians(yaw)))
    half = p["line_separation"] * 0.5
    a = unreal.Vector(centre[0] - fwd[0] * half, centre[1] - fwd[1] * half, 200)
    b = unreal.Vector(centre[0] + fwd[0] * half, centre[1] + fwd[1] * half, 200)
    path = unreal.NavigationSystemV1.find_path_to_location_synchronously(WORLD, a, b, NAVS["MediumTank"])
    if path is None or not path.is_valid() or path.is_partial():
        return share * 0.5, None
    ratio = path.get_path_length() / max(1.0, p["line_separation"])
    return share - max(0.0, ratio - 1.15) * 0.5, ratio


def run():
    results = {}
    for site, (region, preset, (x0, x1, y0, y1), yaws) in SITES.items():
        p = PRESETS[preset]
        best = []
        x = x0
        while x <= x1:
            y = y0
            while y <= y1:
                if project((x, y), "HeavyTank") is not None:
                    for yaw in (yaws or range(0, 180, 15)):
                        s, ratio = score((x, y), float(yaw), p)
                        best.append((s, x, y, yaw, ratio))
                y += STEP
            x += STEP
        best.sort(reverse=True)
        results[site] = {"region": region, "preset": preset,
                         "top": [dict(score=round(b[0], 3), x=b[1], y=b[2], yaw=b[3], path_ratio=b[4]) for b in best[:6]]}
        print("ARENA_CANDIDATE", site, json.dumps(results[site]["top"][:4]))
    with open("D:/UE5Projects/RTS_Survival/Saved/MenuBerlin/arena_candidates.json", "w") as handle:
        json.dump(results, handle, indent=1)


run()

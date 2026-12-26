"""Throwaway-editor test of the three pockets on RTS_ToCopySmall (never saved): states, food, tunnel, points, gates, a real truck, shell holes,
a falling house; with POC_PICS=1 (graphics card) the game-camera pictures instead.  Launch: test.sh <log> [POC_PICS=1] [POC_VIEWS=...]
Results: Saved/Warsaw/pockets/test/result*.json and *.png"""
import json
import math
import os
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/pockets")
import pockets_layout as L  # noqa: E402

ROOT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/pockets/test/"
PLACE = json.load(open("D:/UE5Projects/RTS_Survival/Saved/Warsaw/pockets/placement.json"))["actors"]
KIT = json.load(open("D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawPockets/warsaw_pockets_kit.json"))["meshes"]
TRUCK = "/Game/RTS_Survival/Blueprints/GroundVehicles/SupplyTruck/BP_Ger_OpelSupplyTruck.BP_Ger_OpelSupplyTruck_C"
PICS = os.environ.get("POC_PICS", "0") == "1"
SPOT = {"BR": (-7500, -7000), "PW": (2500, -7000), "OT": (-2500, 2500)}        # yard centre on the test map
S = {"phase": "wait_load", "t": 0.0, "mark": 0.0, "log": [], "yard": {}, "part": {}, "truck": {}, "z": {}, "fails": []}
PENDING = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/pockets/import_pending"
VIEWS = {"rooms": ((0, 26, 0), -90, 56, 40), "game": ((0, 0, 0), -90, 52, 62), "near": ((0, 0, 0), -90, 50, 42), "store": (None, -90, 48, 24), "tunnel": ((13, -11, 0), -90, 48, 27),
         "guns": ((12, 22, 3), -90, 50, 34), "low": ((0, -4, 2), -90, 32, 48), "max": ((0, 0, 0), -90, 60, 75),
         "usual": ((0, 0, 0), -90, 58, 30, 90), "wide": ((0, 0, 0), -90, 58, 52, 90), "mouth": ((13, -10, 0), -90, 55, 18, 90), "whole": ((0, 1, 0), -90, 58, 40, 90)}      # the game camera: 90 degrees, arm 1 to 52 m
COPY, CONTENT = L.HOME + "/TMP_WarsawPockets" + ("Dry" if os.environ.get("POC_DRY") else ""), "D:/UE5Projects/RTS_Survival/Content/"


def log(text):
    S["log"].append("%.1f %s" % (S["t"], text))
    unreal.log("POCTEST " + str(text))


def check(ok, text):
    log(("ok   " if ok else "FAIL ") + text)
    if not ok:
        S["fails"].append(text)


def finish():
    log("RESULT " + ("OK" if not S["fails"] else "FAIL %d: %s" % (len(S["fails"]), S["fails"])))
    json.dump(S["log"], open(ROOT + ("result_pictures.json" if PICS else "result.json"), "w"), indent=1)
    S["phase"] = "done"
    unreal.SystemLibrary.quit_editor()


def sub(cls):
    return unreal.get_editor_subsystem(cls)


def eworld():
    return sub(unreal.UnrealEditorSubsystem).get_editor_world()


def gworld():
    return sub(unreal.UnrealEditorSubsystem).get_game_world()


def ground_z(w, x, y):
    hit = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                 False, [], unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit and hit.to_tuple()[0] else 0.0


def at(yard, x, y, up=20.0):
    cx, cy = SPOT[yard]
    return unreal.Vector(cx + x * 100, cy + y * 100, S["z"][yard] + up)


def yard_of(row):
    return row["label"].split("_")[3] if row["label"].startswith("WAR_POC_Yard_") else row["label"].split("_")[2]


def place():
    w = eworld()
    acts = sub(unreal.EditorActorSubsystem)
    for yard, (cx, cy) in SPOT.items():
        zs = [ground_z(w, cx + dx, cy + dy) for dx in (-3000, 0, 3000) for dy in (-3000, 0, 3000)]
        S["z"][yard] = zs[4]
        log("ground %s: %s" % (yard, [round(z) for z in zs]))
    for row in PLACE:
        yard = yard_of(row)
        c = L.YARDS[yard]["centre"]
        x, y = SPOT[yard][0] + row["at"][0] - c[0], SPOT[yard][1] + row["at"][1] - c[1]
        a = acts.spawn_actor_from_object(unreal.load_asset(row["class"].split(".")[0]), unreal.Vector(x, y, S["z"][yard]), unreal.Rotator(0, 0, row["yaw"]))
        a.set_actor_label(row["label"])
        a.set_editor_property("tags", list(row["tags"]) + ["POC=" + row["label"][8:]])
    if not PICS:                                                             # stands for a living part (bell, flywheel): follows the brewery
        a = acts.spawn_actor_from_object(unreal.load_asset(L.HOME + "/" + L.YARDS["OT"]["bp"]), unreal.Vector(9000, 9000, S["z"]["BR"]), unreal.Rotator(0, 0, 0))
        a.set_editor_property("tags", [L.YARDS["BR"]["tag"], "POC=Living"])
        a.set_editor_property("parts_tag", "None")                              # it must not pass the state on to the real Old Town
    if PICS:
        cam = acts.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0, 0, 4000))
        cam.set_editor_property("tags", ["POC=cam"])
        cam.camera_component.set_editor_property("constrain_aspect_ratio", False)
        lighting(acts)
    log("placed %d actors" % len(PLACE))


def real_map():
    """A private copy of the newest saved Ger_Warschau (only terrain touches the real file), never saved; test.sh deletes it afterwards."""
    import shutil
    import time
    real, copy = CONTENT + "RTS_Survival/Maps/GerMissions/Ger_Warschau.umap", CONTENT + COPY[6:] + ".umap"
    if S["t"] < S.get("copy_after", 0):
        return False
    S["copy_after"] = S["t"] + 5
    try:
        before = os.stat(real)
        if time.time() - before.st_mtime < 20:
            return False                                                         # terrain has only just saved it: again in a moment
        shutil.copyfile(real, copy)
        after = os.stat(real)
    except OSError as problem:
        log("map copy: %s" % problem)
        return False
    if (before.st_size, before.st_mtime) != (after.st_size, after.st_mtime):
        return False
    log("map of " + time.strftime("%H:%M:%S", time.localtime(after.st_mtime)))
    unreal.EditorLoadingAndSavingUtils.load_map(COPY)
    if not eworld().get_path_name().startswith(COPY):
        raise RuntimeError("wrong map: " + eworld().get_path_name())
    return True


def dress():
    """Marks our actors on the map; places what the map does not have yet."""
    acts = sub(unreal.EditorActorSubsystem)
    have, missing = {a.get_actor_label(): a for a in acts.get_all_level_actors()}, 0
    for row in PLACE:
        a = have.get(row["label"])
        if a is None:
            missing += 1
            a = acts.spawn_actor_from_object(unreal.load_asset(row["class"].split(".")[0]), unreal.Vector(*row["at"]), unreal.Rotator(0, 0, row["yaw"]))
        a.set_editor_property("tags", list(row["tags"]) + ["POC=" + row["label"][8:]])
        if row["label"].startswith("WAR_POC_Yard_"):
            p, yard = a.get_actor_location(), yard_of(row)
            SPOT[yard], S["z"][yard] = (p.x, p.y), p.z
    line_fronts()
    cam = acts.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0, 0, 4000))
    cam.set_editor_property("tags", ["POC=cam"])
    cam.camera_component.set_editor_property("constrain_aspect_ratio", False)
    log("on the map: %d of ours, %d were missing and placed for the pictures" % (len(PLACE) - missing, missing))


def outline(t, lo, hi):
    """The four ground corners of a local box in the world, and its height span."""
    pts = [t.transform_location(unreal.Vector(x, y, z)) for x, y in ((lo.x, lo.y), (hi.x, lo.y), (hi.x, hi.y), (lo.x, hi.y)) for z in (lo.z, hi.z)]
    return [(q.x, q.y) for q in pts[::2]], min(q.z for q in pts), max(q.z for q in pts)


def depth(a, b):
    """How deep two turned rectangles stand in each other, in cm (0 or less: apart)."""
    if min(a[2], b[2]) - max(a[1], b[1]) <= 0:
        return 0.0
    best = 1e9
    for poly in (a[0], b[0]):
        for i in range(2):
            ex, ey = poly[i + 1][0] - poly[i][0], poly[i + 1][1] - poly[i][1]
            n = math.hypot(ex, ey) or 1.0
            pa, pb = ([(-ey * x + ex * y) / n for x, y in q[0]] for q in (a, b))
            best = min(best, min(max(pa), max(pb)) - max(min(pa), min(pb)))
    return best


def line_fronts():
    """Does one of terrain's low street fronts (SM_WAR_Line_*) stand in a house or in a closed area of ours? Only a report: terrain owns them."""
    ours, line = [], []
    for a in sub(unreal.EditorActorSubsystem).get_all_level_actors():
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            mesh = c.get_editor_property("static_mesh")
            name = mesh.get_name() if mesh else ""
            if not (name.startswith("SM_WAR_Line_") or a.get_actor_label().startswith("WAR_POC_") and not a.get_actor_label().startswith("WAR_POC_Yard_") and c.get_name() == "StaticMesh"):
                continue
            box = mesh.get_bounding_box()
            if isinstance(c, unreal.InstancedStaticMeshComponent):
                line += [("%s #%d" % (name, i), outline(c.get_instance_transform(i, True), box.min, box.max), a) for i in range(c.get_instance_count())]
            else:
                (line if name.startswith("SM_WAR_Line_") else ours).append((a.get_actor_label() + " " + name, outline(c.get_world_transform(), box.min, box.max), a))
        if a.get_actor_label().startswith("WAR_POC_Yard_"):
            for c in a.get_components_by_class(unreal.BoxComponent):
                e = c.get_unscaled_box_extent()
                ours.append((a.get_actor_label() + " " + c.get_name(), outline(c.get_world_transform(), unreal.Vector(-e.x, -e.y, -e.z), e), a))
    bad = 0
    for ln, lo, _la in line:
        near = min((math.hypot(lo[0][0][0] - SPOT[y][0], lo[0][0][1] - SPOT[y][1]), y) for y in SPOT)
        for on, oo, _oa in ours:
            d = depth(lo, oo)
            if d > 5:
                bad += 1
                log("FRONT INSIDE: %s stands %.0f cm deep in %s, front at %s" % (ln, d, on, [(round(x), round(y)) for x, y in lo[0]]))
        if near[0] < 5500:
            log("front near %s: %s, %.0f m from the middle" % (near[1], ln, near[0] / 100))
    log("street fronts on the map %d, ours compared %d, overlaps %d" % (len(line), len(ours), bad))


def lighting(acts):
    for a in acts.get_all_level_actors():
        n = a.get_class().get_name()
        if n == "DirectionalLight":
            a.light_component.set_intensity(3.0)
            a.light_component.set_light_color(unreal.LinearColor(1.0, 0.95, 0.88, 1.0))
            a.set_actor_rotation(unreal.Rotator(0.0, -46.0, -140.0), False)
            a.light_component.set_light_function_material(None)
        elif n == "SkyLight":
            a.light_component.set_editor_property("cubemap", unreal.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"))
            a.light_component.set_intensity(1.0)
        elif n == "ExponentialHeightFog":
            a.component.set_fog_density(0.003)


def collect():
    for a in unreal.GameplayStatics.get_all_actors_of_class(gworld(), unreal.Actor):
        for t in a.get_editor_property("tags"):
            t = str(t)
            if t == "POC=cam":
                S["cam"] = a
            elif t.startswith("POC=Yard_"):
                S["yard"][t[9:]] = a
            elif t.startswith("POC="):
                S["part"][t[4:]] = a
    log("in play: yards %s, parts %d" % (sorted(S["yard"]), len(S["part"])))


# ------------------------------------------------------------------ states
def comps(a, cls):
    return a.get_components_by_class(cls)


def shown(yard, look, food, dig):
    """Compares every tagged mesh, light and scorch decal with what its tags promise. Returns the wrong ones."""
    wrong = []
    names = ("Hungry", "Joined", "Fallen")
    for c in list(comps(S["yard"][yard], unreal.StaticMeshComponent)) + list(comps(S["yard"][yard], unreal.PointLightComponent)) + list(comps(S["yard"][yard], unreal.DecalComponent)):
        tags = {str(t) for t in c.get_editor_property("component_tags")}
        want = not (tags & set(names)) or names[look] in tags
        foods = [int(t[4]) for t in tags if t.startswith("Food")]
        digs = [int(t[3]) for t in tags if t.startswith("Dig")]
        want = want and (not foods or (foods[0] <= food and look != 2)) and (not digs or dig in digs)
        solid = not isinstance(c, unreal.StaticMeshComponent) or "Solid" not in tags or (c.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION) == want
        if c.is_visible() != want or not solid:
            wrong.append(c.get_name())
    return wrong


def state(yard, look, instant):
    S["yard"][yard].set_warsaw_state(look, instant)


def get_state(yard):
    return S["yard"][yard].get_warsaw_state()


def burnt(yard):
    """(houses that wear a burnt material, all houses)"""
    mats = total = 0
    for name, a in S["part"].items():
        if not name.startswith(yard) or "Barricade" in name:
            continue
        total += 1
        m = [c for c in comps(a, unreal.StaticMeshComponent) if c.get_name() == "StaticMesh"][0]
        mats += any("Burnt" in m.get_material(i).get_name() for i in range(m.get_num_materials()))
    return mats, total


def states():
    for yard, a in S["yard"].items():
        food = L.YARDS[yard]["food"]
        check(get_state(yard) == 0 and a.get_food_stage() == food and not shown(yard, 0, food, 0), "%s starts hungry with food stage %d, wrong parts %s" % (yard, food, shown(yard, 0, food, 0)))
        for look, instant in ((1, True), (2, True), (0, True), (1, False), (2, False), (0, False), (2, True), (1, True)):
            state(yard, look, instant)
            bad = shown(yard, look, food, 0)
            mats, total = burnt(yard)
            if yard == "BR":
                check(S["part"]["Living"].get_warsaw_state() == look, "a living part of the brewery follows to state %d" % look)
            check(get_state(yard) == look and not bad and (mats > 0) == (look == 2), "%s state %d instant %s: wrong parts %s, burnt materials on %d of %d houses" % (yard, look, instant, bad, mats, total))
        for stage in range(5):
            a.set_food_stage(stage)
            check(not shown(yard, 1, stage, 0), "%s food stage %d" % (yard, stage))
        for share, want in ((0.0, 0), (0.01, 1), (0.5, 2), (0.76, 4), (1.0, 4)):
            a.set_food_share(share)
            check(a.get_food_stage() == want, "%s food share %.2f gives stage %d" % (yard, share, a.get_food_stage()))
        check(len(comps(a, unreal.DecalComponent)) == len(L.scorch(yard)), "%s has its %d scorch decals" % (yard, len(L.scorch(yard))))
        points = {t: len(a.get_points(t)) for t in ("Delivery", "GunMount", "Defender", "Dig", "SmokeTop", "Burst")}
        log("%s points %s" % (yard, points))
        check(points["Delivery"] == 1 and points["Defender"] == 6 and (points["GunMount"] == 2) == (yard == "PW") and (points["Dig"] > 0) == (yard == "OT"), "%s has its points" % yard)
    for stage in (1, 2, 3):
        S["yard"]["OT"].set_dig_stage(stage, stage == 2)
        check(not shown("OT", 1, 4, stage), "OT dig stage %d, wrong parts %s" % (stage, shown("OT", 1, 4, stage)))
    for g in S["yard"]["PW"].get_points("GunMount"):
        p = g.translation
        hit = unreal.SystemLibrary.line_trace_single(gworld(), p + unreal.Vector(0, 0, 100), p - unreal.Vector(0, 0, 100), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
        ok = bool(hit) and hit.to_tuple()[0]
        check(ok and abs(hit.to_tuple()[4].z - p.z) < 12, "gun mount stands on the roof: roof is %.0f cm from the point" % (hit.to_tuple()[4].z - p.z if ok else 9999))


# ------------------------------------------------------------------ ways
def navs():
    return list(unreal.GameplayStatics.get_all_actors_of_class(gworld(), unreal.RecastNavMesh))


def on_nav(nav, p):
    r = unreal.NavigationSystemV1.project_point_to_navigation(gworld(), p, nav, None, unreal.Vector(25, 25, 150))
    return bool(r[0]) if isinstance(r, tuple) else (r if isinstance(r, bool) else r is not None)


def way(nav, a, b):
    p = unreal.NavigationSystemV1.find_path_to_location_synchronously(gworld(), a, b, nav)
    pts = list(p.get_editor_property("path_points")) if p else []
    if not pts or p.is_partial() or (pts[-1] - b).length() > 150:
        return None
    return sum((pts[i + 1] - pts[i]).length() for i in range(len(pts) - 1)) / (b - a).length()


def lane(nav, yard, a, b):
    """Free width of a gate for this agent's centre line, in metres, at the wall."""
    mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
    across = (1, 0) if a[0] == b[0] else (0, 1)
    free = [k * 0.25 for k in range(-40, 41) if on_nav(nav, at(yard, mid[0] + across[0] * k * 0.25, mid[1] + across[1] * k * 0.25))]
    run = [f for f in free if all(any(abs(g - k * 0.25) < 0.01 for g in free) for k in range(min(0, round(f * 4)), max(0, round(f * 4)) + 1))]
    return (max(run) - min(run)) if run else 0.0


def circle(nav, yard, x, y):
    """Largest free circle for the agent centre round a point."""
    r = 0.0
    while r < 12 and all(on_nav(nav, at(yard, x + (r + 0.5) * math.cos(k * math.pi / 8), y + (r + 0.5) * math.sin(k * math.pi / 8))) for k in range(16)):
        r += 0.5
    return r


def ways(label):
    for nav in navs():
        name = nav.get_name()
        for yard, c in L.YARDS.items():
            d = c["points"]["Delivery"][0]
            if label == "alive":
                best = max(((circle(nav, yard, x, y), x, y) for x in range(-20, 21, 2) for y in range(-20, 21, 2)))
                log("%s %s turning circle at delivery %.1f m, best %.1f m at (%d, %d)" % (name, yard, circle(nav, yard, d[0], d[1]), *best))
            for gate, a, b, width, truck in c["gates"]:
                r, free = way(nav, at(yard, *a), at(yard, d[0], d[1])), lane(nav, yard, a, b)
                text = "%s %s %s gate %s (%.1f m): way in %s, free lane for the centre %.1f m" % (label, name, yard, gate, width, "%.2f x straight" % r if r else "NONE", free)
                small = any(s in name.lower() for s in ("infantry", "squad", "human", "soldier", "small", "light", "default"))
                check(r is not None and r < 2.2, text) if (truck or small) else log("     " + text)
        for yard in L.YARDS:
            inside = [n for n, a in S["part"].items() if n.startswith(yard) and "Barricade" not in n and on_nav(nav, a.get_actor_location() + unreal.Vector(0, 0, 20))]
            check(not inside, "%s %s: no way through the houses %s" % (name, yard, inside))


DRIVES = {}


def drive_start():
    cls = unreal.load_class(None, TRUCK)
    for yard, c in L.YARDS.items():
        gates = [g for g in c["gates"] if g[4]]
        (g1, a1, _b1, _w, _t), (g2, a2, _b2, _w2, _t2) = gates
        d = c["points"]["Delivery"][0]
        p = at(yard, *a1, up=80)
        yaw = math.degrees(math.atan2(d[1] - a1[1], d[0] - a1[0]))
        t = unreal.MissionMapTestLibrary.map_test_spawn_actor(gworld(), cls, p, unreal.Rotator(0, 0, yaw))
        DRIVES[yard] = dict(t=t, legs=[("in by " + g1, d[:2]), ("turn round and out by " + g1, a1), ("in by " + g1, d[:2]), ("out by " + g2, a2)], leg=-1, since=S["t"], log=[], bad=t is None)
        log("truck %s: %s" % (yard, t.get_name() if t else "NOT SPAWNED"))


def drive_tick():
    """True when all trucks are done."""
    busy = False
    for yard, r in DRIVES.items():
        if r["bad"] or r["leg"] >= len(r["legs"]):
            continue
        busy = True
        try:
            p = r["t"].get_actor_location()
        except Exception:  # noqa: BLE001
            r["bad"] = True
            check(False, "truck %s died on the way" % yard)
            continue
        there = False
        if r["leg"] >= 0:
            goal = at(yard, *r["legs"][r["leg"]][1])
            left = math.hypot(goal.x - p.x, goal.y - p.y)
            there = left < 350
            if not there and S["t"] - r["since"] > 75:
                r["bad"] = True
                check(False, "truck %s: %s not reached, %.0f cm left" % (yard, r["legs"][r["leg"]][0], left))
                continue
            if there:
                check(True, "truck %s: %s in %.0f s" % (yard, r["legs"][r["leg"]][0], S["t"] - r["since"]))
        if there or (r["leg"] < 0 and S["t"] - r["since"] > 4):
            r["leg"] += 1
            r["since"] = S["t"]
            if r["leg"] < len(r["legs"]):
                goal = at(yard, *r["legs"][r["leg"]][1])
                r["t"].move_to_location(goal, True, unreal.Rotator(0, 0, 0), False)
    return not busy


# ------------------------------------------------------------------ damage
def mesh_of(a):
    return [c for c in comps(a, unreal.StaticMeshComponent) if c.get_name() == "StaticMesh"][0]


def holes():
    for name, a in sorted(S["part"].items()):
        if "Barricade" in name or name == "Living":
            continue
        m, h = mesh_of(a), a.get_component_by_class(unreal.WallHoleDamageComponent)
        c = a.get_actor_location()
        lo, hi = KIT["SM_WAR_" + name]["bounds_m_unreal"]
        area = 0.0
        for k, off in enumerate((0.0, 0.35, -0.35, 0.2)):
            s = c + unreal.Vector(lo[0] * 100 + (hi[0] - lo[0]) * 50 + off * (hi[0] - lo[0]) * 100, 4000 if k < 2 else -4000, 170 + 60 * k)
            d = unreal.Vector(0, -1 if k < 2 else 1, 0)
            hit = m.line_trace_component(s, s + d * 9000, False, False, False)
            if hit:
                area += h.debug_fire_test_hit(hit[0], d, 88.0)
        check(area > 0 and h.get_hole_count() > 0, "holes %s: %d, %.1f m2, slot 0 %s" % (name, h.get_hole_count(), area, m.get_material(0).get_name()))


def kill():
    S["fell"] = {}
    for name in ("BR_N1", "PW_W1", "OT_W1", "OT_E2", "BR_Hall", "PW_E1", "PW_Boiler"):
        a = S["part"][name]
        S["fell"][name] = a.get_actor_location()
        unreal.GameplayStatics.apply_damage(a, 1.0e7, None, None, unreal.DamageType)


def after_kill():
    for name, was in S["fell"].items():
        a = S["part"][name]
        ok = unreal.SystemLibrary.is_valid(a)
        moved = (a.get_actor_location() - was).z if ok else 0.0
        stays = "SM_WAR_" + name in L.NEVER_FALLS
        top = KIT["SM_WAR_" + name]["bounds_m_unreal"][1][2] * 100
        check(ok and (abs(moved) < 1) == stays, "zero health %s: actor stays %s, sank %.0f of %.0f cm" % (name, ok, -moved, top))


# ------------------------------------------------------------------ pictures
RULES = {"BR": "Brewery", "PW": "Power", "OT": "OldTown"}                # names of the pockets in the mission's console command
LOOKS = ("hungry", "joined", "fallen")


def shots():
    """(yard, state, name). On the map the mission's director puts every yard back to its own rules four times a second: the state must come from the
    rules (Warsaw Feed / Kill), a direct set_warsaw_state is undone at once."""
    want = os.environ.get("POC_VIEWS", "")
    out = [(y, look, n) for look, n in ((2, "fallen"), (1, "joined"), (1, "nolamps")) for y in RULES]      # fallen is for ever in the mission: the joined ones need a new game
    return [s for s in out if not want or any(w in "%s_%s" % (s[0], s[2]) for w in want.split(","))]


def evidence(yard):
    """What the yard really shows now: (state, {kind: number}, wrong parts)."""
    a = S["yard"][yard]
    look, seen = get_state(yard), {}
    for c in a.get_components_by_class(unreal.SceneComponent):
        tags = {str(t) for t in c.get_editor_property("component_tags")}
        if not tags & {"Hungry", "Joined", "Fallen"}:
            continue
        if isinstance(c, unreal.PointLightComponent):
            kind, on = "lamps", c.is_visible()
        elif isinstance(c, unreal.NiagaraComponent):
            kind, on = ("fire+smoke" if "Fallen" in tags else "steam"), c.is_active()
        elif isinstance(c, unreal.DecalComponent):
            kind, on = "scorch", c.is_visible()
        elif isinstance(c, unreal.StaticMeshComponent):
            kind, on = c.get_name().replace("Mesh_", ""), c.is_visible()          # Joined: tables; JoinedCloth: garlands, washing; Glow: windows; Fallen: ruins; FallenCloth: Harvest flag
        else:
            continue
        seen[kind] = seen.get(kind, 0) + int(on)
    return look, seen, shown(yard, look, a.get_food_stage(), a.get_dig_stage()) if hasattr(a, "get_dig_stage") else []


def others(yard, look):
    """Parts of other packages that follow this yard: how many have its state."""
    found = [a for a in unreal.GameplayStatics.get_all_actors_with_tag(gworld(), L.YARDS[yard]["tag"]) if a.get_class().get_name().find("BP_WAR_%s_" % yard) < 0]
    states_ = []
    for a in found:
        try:
            states_.append(a.get_warsaw_state())
        except Exception:  # noqa: BLE001
            pass
    return "%d of %d stateful followers" % (sum(v == look for v in states_), len(states_))


def lamps(yard, on):
    """Joined by day without its lamps and lit windows: do the flags, bunting, washing and tables still say it?"""
    for c in S["yard"][yard].get_components_by_class(unreal.SceneComponent):
        if c.get_name().startswith("Lamp_") or c.get_name().endswith("Glow"):
            c.set_hidden_in_game(not on)


def aim(yard, view="whole"):
    t, yaw, pitch, dist, fov = (VIEWS[view] + (65,))[:5]
    ya, p = math.radians(yaw), math.radians(pitch)
    f = unreal.Vector(math.cos(p) * math.cos(ya), math.cos(p) * math.sin(ya), -math.sin(p))
    c = S["cam"]
    c.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_actor_location(at(yard, t[0], t[1], t[2] * 100) - f * dist * 100, False, True)
    c.set_actor_rotation(unreal.Rotator(0, -pitch, yaw), True)
    c.camera_component.set_field_of_view(float(fov))
    unreal.GameplayStatics.get_player_controller(gworld(), 0).set_view_target_with_blend(c, 0.0)


def camera_off():
    seen = unreal.GameplayStatics.get_player_camera_manager(gworld(), 0).get_camera_location()
    return (seen - S["cam"].get_actor_location()).length()


def go(step):
    S["shot_step"], S["mark"] = step, S["t"]
    return False


def pictures():
    """One picture at a time: order the state from the mission, see it arrive and stay, look at the yard, take the picture, wait for its file, look again."""
    step_, since = S.get("shot_step", "next"), S["t"] - S["mark"]
    if step_ == "next":
        if not S["shots"]:
            return True
        if S["shots"][0][1] == 1 and get_state(S["shots"][0][0]) == 2:
            return "new game"
        yard, look, name = S["now"] = S["shots"].pop(0)
        if not S.get("proof") and os.environ.get("POC_DRY"):
            S["proof"] = True
            state(yard, look, True)
            log("proof: %s set to %d directly, reads %d" % (yard, look, get_state(yard)))
            return go("proof")
        return go("order")
    yard, look, name = S["now"]
    if step_ == "proof":
        if since < 1.5:
            return False
        log("proof: %s reads %d after 1.5 s: the mission's director %s" % (yard, get_state(yard), "took it back" if get_state(yard) != look else "left it"))
        return go("order")
    if step_ == "order":
        if get_state(yard) != look:
            if since > 25:
                check(False, "%s never became %s" % (yard, LOOKS[look]))
                return True                                                      # the others would fail too: give the card back
            if S["t"] - S.get("ordered", -9) > 3:
                S["ordered"] = S["t"]
                unreal.SystemLibrary.execute_console_command(gworld(), "Warsaw Feed %s 4" % RULES[yard] if look == 1 else "Warsaw Kill %s" % RULES[yard])
            return False
        lamps(yard, name != "nolamps")
        aim(yard)
        return go("stand")
    if step_ == "stand":
        if since < (10.0 if look == 2 else 4.0):                                  # smoke over a fallen yard needs time to stand
            return False
        aim(yard)
        return go("ready")
    if step_ == "ready":
        if since < 0.5:
            return False
        got, seen, wrong = evidence(yard)
        if name == "nolamps":                                                     # hidden by this script on purpose
            wrong = [n for n in wrong if not n.startswith("Lamp_") and not n.endswith("Glow")]
        log("%s_%s: state %d, %s, wrong parts %s, %s, camera off by %.0f cm" % (yard, name, got, seen, wrong, others(yard, look), camera_off()))
        check(got == look and not wrong and camera_off() < 50, "%s_%s stands before the picture" % (yard, name))
        if os.environ.get("POC_DRY"):
            return go("after")
        kind = "steam" if look == 1 else "fire+smoke"                            # Niagara never runs without a graphics card, so only here
        want = sum(("Joined" if look == 1 else "Fallen") in e[-1] for e in L.YARDS[yard]["effects"])
        check(seen.get(kind, 0) == want, "%s_%s has %d of %d %s effects running" % (yard, name, seen.get(kind, 0), want, kind))
        S["file"], S["asked"] = "%sr6_%s_%s.png" % (ROOT, yard, name), __import__("time").time()
        S["busy"] = True
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, S["file"], camera=S["cam"])
        S["busy"] = False
        return go("file")
    if step_ == "file":
        there = os.path.exists(S["file"]) and os.path.getmtime(S["file"]) >= S["asked"]
        if not there and since < 25:
            return False
        check(there, "%s_%s has its file" % (yard, name))
        return go("after")
    if step_ == "after" and since > 1.5:                                          # the engine writes the picture twice, a few frames apart
        check(get_state(yard) == look and camera_off() < 50, "%s_%s still stands after the picture" % (yard, name))
        return go("next")
    return False


# ------------------------------------------------------------------ the run
def building(w):
    return bool(unreal.NavigationSystemV1.is_navigation_being_built(w))


def step():
    ph, since = S["phase"], S["t"] - S["mark"]
    if ph == "wait_load" and PICS and S["t"] < 300 and os.path.exists(PENDING):
        return None                                                              # an import of ours is still being saved: load nothing yet
    if ph == "wait_load" and PICS and os.path.exists(PENDING):
        S["fails"].append("the import is not done: no pictures of old assets")
        finish()
        return None
    if ph == "wait_load" and S["t"] > 15 and PICS:
        S["phase"] = "placing"
        return "opened" if real_map() else "wait_load"
    if ph == "opened" and since > 10:
        dress()
        return "settle"
    if ph == "settle" and since > 10:
        sub(unreal.LevelEditorSubsystem).editor_request_begin_play()
        return "pie"
    if ph == "wait_load" and S["t"] > 15:
        S["phase"] = "placing"
        place()
        unreal.SystemLibrary.execute_console_command(eworld(), "RebuildNavigation")
        return "ednav"
    if ph == "ednav" and since > 5 and (not building(eworld()) or since > 200):
        log("editor navigation ready after %.0f s" % since)
        sub(unreal.LevelEditorSubsystem).editor_request_begin_play()
        return "pie"
    if ph == "pie" and gworld() is not None and since > 12:
        who_plays = unreal.GameplayStatics.get_player_controller(gworld(), 0).get_class().get_name()
        if who_plays == "PlayerController":                                      # Ctrl was held on the keyboard as play began: the engine then starts a spectator, without the mission
            S["spectator"] = S.get("spectator", 0) + 1
            log("started as a spectator (Ctrl held at the keyboard), try %d" % S["spectator"])
            if S["spectator"] > 3:
                S["fails"].append("only spectator games")
                finish()
                return None
            sub(unreal.LevelEditorSubsystem).editor_request_end_play()
            return "ending"
        unreal.GameplayStatics.set_game_paused(gworld(), False)
        for cmd in ("scalability 3", "ShowFlag.PostProcessMaterial 0", "ShowFlag.HUD 0") if PICS else ("scalability 3",):
            unreal.SystemLibrary.execute_console_command(gworld(), cmd)
        collect()
        if PICS:
            S.setdefault("shots", shots())
            return "warm"
        states()
        return "nav"
    if ph == "warm" and since > 25:
        return "pics"
    if ph == "pics":
        done = pictures()
        if done == "new game":
            log("a new game for the joined pictures")
            for key in ("yard", "part"):
                S[key] = {}
            S.pop("cam", None)
            S["shot_step"] = "next"
            sub(unreal.LevelEditorSubsystem).editor_request_end_play()
            return "ending"
        if done:
            finish()
    if ph == "ending" and since > 6 and gworld() is None:
        sub(unreal.LevelEditorSubsystem).editor_request_begin_play()
        return "pie"
    if ph == "nav" and since > 5 and (not building(gworld()) or since > 60):
        ways("alive")
        drive_start()
        return "drive"
    if ph == "drive" and drive_tick():
        holes()
        kill()
        return "after"
    if ph == "after" and since > 14:
        after_kill()
        ways("after the fall")
        finish()
    return None


def tick(delta):
    S["t"] += delta
    if S.get("busy") or S["phase"] == "done":
        return
    try:
        new = step()
        if new:
            S["phase"], S["mark"] = new, S["t"]
    except Exception as error:  # noqa: BLE001
        import traceback
        S["busy"] = False
        for line in traceback.format_exc().splitlines()[-6:]:
            log("ERR " + line)
        S["fails"].append("exception in %s: %r" % (S["phase"], error))
        finish()
    if S["t"] > (480 if PICS else 1000) and S["phase"] != "done":
        S["fails"].append("timeout in " + S["phase"])
        finish()


os.makedirs(ROOT, exist_ok=True)
unreal.register_slate_post_tick_callback(tick)
log("script loaded")

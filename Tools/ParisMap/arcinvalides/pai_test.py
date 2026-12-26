"""Throwaway-editor test of the Arc and the Invalides on RTS_ToCopySmall (never saved): game-camera pictures, runtime
setup, navigation (tank through the arch, infantry through the wing gaps), shell holes, real tank fire, and no collapse at
zero health. Launch: pai_test.sh <logname>. Results: Saved/Paris/arcinvalides/test/*.png + result.json"""
import json
import math
import os

import unreal

ROOT = "D:/UE5Projects/RTS_Survival/Saved/Paris/arcinvalides/test/"
PLACE = json.load(open("D:/UE5Projects/RTS_Survival/Saved/Paris/arcinvalides/placement.json"))["actors"]
TANK = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C"
OFF = {"Arc": (-8000, -4000)}                               # map position -> test map position
OFF_INV = (8500, -8000)
ARC, CIRCLE = (6000, -1500), (-5000, 0)
TANKS = {"Arc": (6000 + 850, -1500 + 4000, -90), "Dome": (-7700 - 4200, -800, 0)}
PICS = os.environ.get("PAI_PICS", "1") == "1"
S = {"phase": "wait_load", "t": 0.0, "mark": 0.0, "log": [], "a": {}, "tanks": {}, "pics": [], "z": 0.0}
#        name: (target x, y, z, yaw, pitch, distance)
VIEWS = {
    "arc_south": (6000, -1500, 800, 0, 52, 4800), "arc_se": (5800, -1400, 900, -40, 50, 4600), "arc_ne": (6000, -1500, 900, -140, 50, 4600),
    "arc_circle": (6000, 0, 0, 0, 58, 4600), "arc_side": (6000, -1500, 1200, -90, 15, 5000), "arc_close": (5100, -1100, 1300, -35, 45, 2500),
    "inv_south": (-7700, 0, 1000, 0, 52, 5200), "inv_se": (-7700, 0, 1000, -40, 50, 5000), "inv_close": (-7800, 200, 2000, -35, 45, 2500),
    "inv_court": (-5000, 0, 0, 0, 58, 4600), "inv_court_north": (-5000, 0, 0, 180, 56, 4600), "inv_wing_w": (-3700, -3300, 300, -90, 50, 2800),
    "inv_wing_e": (-3700, 3300, 300, 90, 50, 2800), "inv_cannons": (-2050, -2100, 60, 35, 48, 1900), "inv_all": (-5800, 0, 0, -25, 52, 9500),
}


def log(text):
    S["log"].append("%.1f %s" % (S["t"], text))
    unreal.log("PAITEST " + str(text))


def finish():
    json.dump(S["log"], open(ROOT + ("result.json" if PICS else "result_nogpu.json"), "w"), indent=1)
    S["phase"] = "done"
    unreal.SystemLibrary.quit_editor()


def eworld():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def gworld():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def building(w):
    try:
        return bool(unreal.NavigationSystemV1.is_navigation_being_built(w))
    except Exception:  # noqa: BLE001
        return False


def ground_z(w, x, y):
    hit = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                 False, [], unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit and hit.to_tuple()[0] else 0.0


def lighting():
    for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        n = a.get_class().get_name()
        if n == "DirectionalLight":
            c = a.light_component
            c.set_intensity(3.4)
            c.set_light_color(unreal.LinearColor(0.93, 0.95, 1.0, 1.0))
            a.set_actor_rotation(unreal.Rotator(0.0, -48.0, 40.0), False)
            c.set_light_function_material(None)
        elif n == "SkyLight":
            c = a.light_component
            c.set_editor_property("cubemap", unreal.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"))
            c.set_intensity(1.15)
        elif n == "ExponentialHeightFog":
            a.component.set_fog_density(0.0035)


def place():
    w = eworld()
    acts = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    zs = []
    for row in PLACE:
        key = row["label"].replace("PAR_ARCINV_", "")
        dx, dy = OFF.get(key, OFF_INV)
        x, y = row["at"][0] + dx, row["at"][1] + dy
        z = ground_z(w, x, y)
        zs.append(round(z))
        a = acts.spawn_actor_from_object(unreal.load_asset(row["class"].split(".")[0]), unreal.Vector(x, y, z), unreal.Rotator(0, 0, row["yaw"]))
        a.set_actor_label(row["label"])
        a.set_editor_property("tags", ["PAI_" + key])
    log("placed %d, ground %s" % (len(PLACE), zs))
    for key, (x, y, yaw) in TANKS.items():
        t = acts.spawn_actor_from_object(unreal.load_asset(TANK.split(".")[0]), unreal.Vector(x, y, ground_z(w, x, y) + 50), unreal.Rotator(0, 0, yaw))
        t.get_component_by_class(unreal.RTSComponent).set_editor_property("owning_player", 1)
        t.set_editor_property("tags", ["PAI_T_" + key])
    if PICS:                                     # spawning a native class crashes under -nullrhi
        cam = acts.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0, 0, 4000))
        cam.set_editor_property("tags", ["PAI_CAM"])
        cam.camera_component.set_editor_property("constrain_aspect_ratio", False)
    lighting()


def alive(a):
    try:
        return a is not None and unreal.SystemLibrary.is_valid(a)
    except Exception:  # noqa: BLE001 - Python already lost the object
        return False


def mesh_of(a):
    return [c for c in a.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == "StaticMesh"][0]


def on_nav(w, x, y):
    r = unreal.NavigationSystemV1.k2_project_point_to_navigation(w, unreal.Vector(x, y, S["z"] + 20), None, None, unreal.Vector(20, 20, 120)) \
        if hasattr(unreal.NavigationSystemV1, "k2_project_point_to_navigation") else \
        unreal.NavigationSystemV1.project_point_to_navigation(w, unreal.Vector(x, y, S["z"] + 20), None, None, unreal.Vector(20, 20, 120))
    return bool(r[0]) if isinstance(r, tuple) else (r if isinstance(r, bool) else r is not None)


def path(w, a, b, nav):
    p = unreal.NavigationSystemV1.find_path_to_location_synchronously(w, unreal.Vector(a[0], a[1], S["z"] + 20), unreal.Vector(b[0], b[1], S["z"] + 20), nav)
    pts = list(p.get_editor_property("path_points")) if p else []
    if not pts:
        return "none"
    ln = sum((pts[i + 1] - pts[i]).length() for i in range(len(pts) - 1))
    return "%.0f/%.0f%s" % (ln, math.dist(a, b), " PARTIAL" if p.is_partial() else "")


def nav_checks(w, label):
    navs = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.RecastNavMesh)
    routes = {"arch main passage": ((ARC[0], ARC[1] - 1500), (ARC[0], ARC[1] + 1500)), "arch cross passage": ((ARC[0] - 2200, ARC[1]), (ARC[0] + 2200, ARC[1])),
              "wing W gap": ((-3700 + 743, -4300), (-3700 + 743, -2700)), "wing E gap": ((-3700 + 1040, 4300), (-3700 + 1040, 2700)),
              "court from north": ((-500, 0), CIRCLE), "through dome (must detour)": ((-9900, 0), (-6000, 0)), "through wing W (must detour)": ((-4600, -4300), (-4600, -2700))}
    for nav in navs:
        log("NAV %s %s: " % (label, nav.get_name()) + "; ".join("%s %s" % (k, path(w, a, b, nav)) for k, (a, b) in routes.items()))
    bad = tot = 0
    for key, a in S["a"].items():
        for c in a.get_components_by_class(unreal.BoxComponent):
            if c.get_name().startswith("NavBlock_"):
                tot += 1
                p = c.get_world_location()
                bad += on_nav(w, p.x, p.y)
    log("NAV %s nav box centres still walkable: %d of %d; passage centre walkable %s; circle centre walkable %s" % (
        label, bad, tot, on_nav(w, *ARC), on_nav(w, *CIRCLE)))


def shot(name):
    x, y, z, yaw, pitch, dist = VIEWS[name.split("@")[-1]]
    ya, p = math.radians(yaw), math.radians(pitch)
    f = unreal.Vector(math.cos(p) * math.cos(ya), math.cos(p) * math.sin(ya), -math.sin(p))
    c = S["cam"]
    c.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_actor_location(unreal.Vector(x, y, S["z"] + z) - f * dist, False, True)
    c.set_actor_rotation(unreal.Rotator(0, -pitch, yaw), True)
    c.camera_component.set_field_of_view(65.0)
    unreal.GameplayStatics.get_player_controller(gworld(), 0).set_view_target_with_blend(c, 0.0)


def pictures(next_phase):
    if S["t"] - S["mark"] < (2.5 if S.get("pending") else 5.0):
        return
    if S.get("pending"):
        name = S.pop("pending")
        S["mark"] = S["t"]
        S["busy"] = True
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, "%s%s.png" % (ROOT, name.replace("@", "_")), camera=S["cam"])
        S["busy"] = False
    elif S["pics"] and PICS:
        S["pending"] = S["pics"].pop(0)
        shot(S["pending"])
        S["mark"] = S["t"]
    else:
        S["phase"], S["mark"] = next_phase, S["t"]


def runtime():
    w = gworld()
    for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor):
        for t in a.get_editor_property("tags"):
            t = str(t)
            if t == "PAI_CAM":
                S["cam"] = a
            elif t.startswith("PAI_T_"):
                S["tanks"][t[6:]] = a
            elif t.startswith("PAI_"):
                S["a"][t[4:]] = a
    S["z"] = S["a"]["Arc"].get_actor_location().z
    for key, a in S["a"].items():
        m = mesh_of(a)
        ch = unreal.CollisionChannel
        log("%s: health %s, mesh %s enabled %s, projectile %s visibility %s pawn %s, slots %s, holes component %s" % (
            key, a.get_editor_property("Health") if isinstance(a, unreal.DestructableEnvActor) else "-", m.get_collision_object_type(), m.get_collision_enabled(),
            m.get_collision_response_to_channel(ch.ECC_PROJECTILE), m.get_collision_response_to_channel(ch.ECC_VISIBILITY), m.get_collision_response_to_channel(ch.ECC_PAWN),
            [m.get_material(i).get_name() for i in range(m.get_num_materials())], bool(a.get_component_by_class(unreal.WallHoleDamageComponent))))


HITS = {   # local start and target in cm: every landmark on several faces and on the lead
    "Arc": [((850, 3000, 700), (850, 560, 760)), ((-600, 3000, 1400), (-600, 560, 1050)), ((1500, 4000, 2600), (600, 580, 2300)), ((3500, 300, 900), (1250, 400, 700)), ((850, -3000, 900), (850, -560, 900))],
    "Dome": [((-4000, -900, 600), (-860, -900, 380)), ((-4000, 500, 900), (-860, -300, 750)), ((900, 4500, 700), (200, 1240, 600)), ((-3500, -2500, 3200), (-450, -420, 2230)), ((300, 4500, 2500), (-90, 520, 1500))],
    "Wing_W": [((-450, 3000, 500), (-450, 300, 300)), ((-1000, 3000, 900), (-1050, 300, 560)), ((-600, 2500, 2200), (-600, 200, 690))],
    "Wing_E": [((450, -3000, 500), (450, -300, 300)), ((-300, -3000, 900), (-300, -300, 560))],
}


def debug_hits():
    for key, hits in HITS.items():
        a = S["a"][key]
        m, h, tr = mesh_of(a), a.get_component_by_class(unreal.WallHoleDamageComponent), a.get_actor_transform()
        for k, (s, e) in enumerate(hits):
            s, e = tr.transform_location(unreal.Vector(*s)), tr.transform_location(unreal.Vector(*e))
            d = (e - s).normal()
            simple, comp = m.line_trace_component(s, s + d * 9000, False, False, False), m.line_trace_component(s, s + d * 9000, True, False, False)
            if not simple:
                log("HOLE %s %d: missed the collision" % (key, k))
                continue
            gap = (comp[0] - s).length() - (simple[0] - s).length() if comp else -1
            health = a.get_editor_property("Health")
            unreal.GameplayStatics.apply_damage(a, 2500.0, None, None, unreal.DamageType)
            area = h.debug_fire_test_hit(simple[0], d, float((88, 105, 75, 122, 88)[k]))
            log("HOLE %s %d: simple-to-visible gap %.0f cm, removed %.2f m2, holes %d, health %.0f -> %.0f, slot0 %s" % (
                key, k, gap, area, h.get_hole_count(), health, a.get_editor_property("Health"), m.get_material(0).get_name()))


def tick(delta):
    S["t"] += delta
    if S.get("busy") or S["phase"] == "done":
        return
    ph = S["phase"]
    try:
        if ph == "wait_load" and S["t"] > 15:
            S["phase"] = "placing"
            place()
            unreal.SystemLibrary.execute_console_command(eworld(), "RebuildNavigation")
            S["phase"], S["mark"] = "ednav", S["t"]
        elif ph == "ednav" and S["t"] - S["mark"] > 4 and (not building(eworld()) or S["t"] - S["mark"] > 120):
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S["phase"], S["mark"] = "pie", S["t"]
        elif ph == "pie" and gworld() is not None and S["t"] - S["mark"] > 12:
            w = gworld()
            unreal.GameplayStatics.set_game_paused(w, False)
            for cmd in ("ShowFlag.PostProcessMaterial 0", "r.TextureStreaming 0", "ShowFlag.HUD 0"):
                unreal.SystemLibrary.execute_console_command(w, cmd)
            runtime()
            S["pics"] = ["warmup@arc_south"] + ["a@" + v for v in os.environ.get("PAI_VIEWS", ",".join(VIEWS)).split(",")]
            S["phase"], S["mark"] = "pics1", S["t"]
        elif ph == "pics1":
            pictures("nav")
        elif ph == "nav" and (not building(gworld()) or S["t"] - S["mark"] > 40):
            nav_checks(gworld(), "alive")
            S["tanks"] = {k: t for k, t in S["tanks"].items() if alive(t)}
            log("tanks alive: %s" % sorted(S["tanks"]))
            for key, tank in S["tanks"].items():
                log("fire order %s -> %s" % (key, tank.attack_actor(S["a"][key], True)))
            S["phase"], S["mark"] = "fire", S["t"]
        elif ph == "fire" and S["t"] - S["mark"] > 30:
            for key in S["tanks"]:
                a = S["a"][key]
                log("TANK FIRE %s: holes %d, health %.0f" % (key, a.get_component_by_class(unreal.WallHoleDamageComponent).get_hole_count(), a.get_editor_property("Health")))
                if alive(S["tanks"][key]):
                    S["tanks"][key].stop_command()
            debug_hits()
            S["pics"] = ["b@" + v for v in ("arc_ne", "arc_side", "inv_south", "inv_close", "inv_wing_w", "inv_wing_e")]
            S["phase"], S["mark"] = "pics2", S["t"]
        elif ph == "pics2":
            pictures("kill")
        elif ph == "kill":
            S["at"] = {}
            for key in HITS:
                a = S["a"][key]
                S["at"][key] = a.get_actor_location()
                unreal.GameplayStatics.apply_damage(a, 1.0e7, None, None, unreal.DamageType)
            S["phase"], S["mark"] = "after", S["t"]
        elif ph == "after" and S["t"] - S["mark"] > 10:
            for key in HITS:
                a = S["a"][key]
                ok = unreal.SystemLibrary.is_valid(a)
                m = mesh_of(a) if ok else None
                log("ZERO HEALTH %s: actor stays %s, health %s, moved %.1f cm, visible %s, collision %s" % (
                    key, ok, a.get_editor_property("Health") if ok else "-", (a.get_actor_location() - S["at"][key]).length() if ok else -1, m and m.is_visible(), m and m.get_collision_enabled()))
            nav_checks(gworld(), "after zero health")
            S["pics"] = ["c@arc_se", "c@inv_se"]
            S["phase"], S["mark"] = "pics3", S["t"]
        elif ph == "pics3":
            pictures("end")
        elif ph == "end":
            log("TEST DONE")
            finish()
    except Exception as error:  # noqa: BLE001
        S["busy"] = False
        log("ERROR %s: %r" % (ph, error))
        finish()
    if S["t"] > 560 and S["phase"] != "done":
        log("timeout in " + S["phase"])
        finish()


os.makedirs(ROOT, exist_ok=True)
unreal.register_slate_post_tick_callback(tick)
log("script loaded")

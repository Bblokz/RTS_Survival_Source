"""Pictures of the Purple Death bodies from the game camera (58 degrees down, 24 to 60 m away), plus shader cost.

Runs in po_look.sh. Builds each scene on RTS_ToCopySmall with plain actors (never saved): the nest with its flaps over a dark
shaft, the mother nest closed and open, an artery from real spline mesh actors, the small pieces, the withered bodies and
the second shapes. PO_SHOTS=nest,heart limits the scenes. Output: Saved/Paris/organisms/look/<PO_TAG>_*.png and look.json.
"""
import json
import math
import os

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/organisms/look/"
ROOT = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/"
DRY = bool(os.environ.get("PO_DRY"))
TAG = os.environ.get("PO_TAG", "u1")
ONLY = [s for s in os.environ.get("PO_SHOTS", "").split(",") if s]
os.makedirs(OUT, exist_ok=True)
S = {"t": 0.0, "phase": "load", "mark": 0.0, "jobs": [], "log": [], "busy": False}
V = unreal.Vector


def log(text):
    S["log"].append(str(text))
    unreal.log("POLOOK " + str(text))


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def rot(yaw=0.0, pitch=0.0):
    return unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw)


def ground(x, y):
    hit = unreal.SystemLibrary.line_trace_single(world(), V(x, y, 20000), V(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit else 0.0


def spawn(cls, at, rotation):
    """The editor's own spawn needs a drawn viewport; the project's test helper does not."""
    return unreal.MissionMapTestLibrary.map_test_spawn_actor(world(), cls, at, rotation)


def spawn_mesh(mesh, at, rotation):
    a = spawn(unreal.StaticMeshActor, at, rotation)
    a.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    a.static_mesh_component.set_static_mesh(mesh)
    return a


def put(name, at, yaw=0.0, pitch=0.0, **parameters):
    mesh = unreal.load_asset(ROOT + "Meshes/SM_PD_" + name)
    a = spawn_mesh(mesh, at, rot(yaw, pitch))
    tune(a.static_mesh_component, parameters)
    return a


def tune(component, parameters):
    if parameters:
        for index in range(component.get_num_materials()):
            instance = component.create_dynamic_material_instance(index, component.get_material(index))
            for key, value in parameters.items():
                if isinstance(value, tuple):
                    instance.set_vector_parameter_value(key, unreal.LinearColor(*value))
                else:
                    instance.set_scalar_parameter_value(key, value)


def block(at, size, dark=False):
    a = spawn_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"), at, rot())
    a.set_actor_scale3d(V(size[0] / 100.0, size[1] / 100.0, size[2] / 100.0))
    if dark:
        a.static_mesh_component.set_material(0, unreal.load_asset("/Engine/EngineDebugMaterials/BlackUnlitMaterial"))
    return a


COLOURS = {"FleshColor": (0.030, 0.011, 0.030), "VesselColor": (0.075, 0.016, 0.070)}
VARIANTS = {"base": (1.0, 0.5, 0.27, 1.0), "dark": (0.55, 0.40, 0.20, 0.5), "light": (1.8, 0.55, 0.32, 2.0)}   # colour, flesh and vessel roughness, glow factor
VARIED = ("nests", "heartopen", "artery_near", "small")


def vary(name):
    """Tries other looks on the instances in memory only."""
    mel = unreal.MaterialEditingLibrary
    factor = VARIANTS[name]
    for path in unreal.EditorAssetLibrary.list_assets(ROOT + "Materials/Organisms", recursive=False):
        instance = unreal.load_asset(path)
        if not isinstance(instance, unreal.MaterialInstanceConstant):
            continue
        glow = S.setdefault("glow", {}).setdefault(path, mel.get_material_instance_scalar_parameter_value(instance, "GlowStrength"))
        for key, value in COLOURS.items():
            mel.set_material_instance_vector_parameter_value(instance, key, unreal.LinearColor(*[c * factor[0] for c in value], 1.0))
        mel.set_material_instance_scalar_parameter_value(instance, "RoughnessFlesh", factor[1])
        mel.set_material_instance_scalar_parameter_value(instance, "RoughnessVessel", factor[2])
        mel.set_material_instance_scalar_parameter_value(instance, "GlowStrength", glow * factor[3])
        mel.update_material_instance(instance)


def place_paris():
    """The bodies in the light of the real map (loaded, never saved)."""
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/RTS_Survival/Maps/COOP/Coop_Paris")
    jobs = []

    def growth(c):
        """An artery with its weak spot, the husks and the small pieces side by side on open street."""
        artery(c)
        for name, x, y, yaw in (("Boil", 900, -900, 0), ("Pustules_A", 800, -450, 30), ("Pustules_B", 850, -200, 0), ("Tendril", 950, 100, 40), ("VeinFan_A", 700, 500, 20),
                                ("VeinFan_B", -700, 300, 160), ("NestHusk", 1700, -300, 0), ("ArteryWeakSpot", -1100, -300, 0)):
            put(name, V(c.x + x, c.y + y, ground(c.x + x, c.y + y)), yaw, **({"Morph": 1.0, "Wither": 1.0} if name == "ArteryWeakSpot" else {}))

    def three(c):
        heart(c, True)
        put("HeartHusk", V(c.x, c.y - 2300, ground(c.x, c.y - 2300)))

    # the player's camera looks west (-Y); "side" looks along +X, across the artery
    for name, x, y, build, distance, up, side in (("paris_nest", 16200, -2700, nest, 3400, 200, False), ("paris_heart", 13000, 22800, three, 5000, 200, False),
                                                  ("paris_growth", -12800, 27500, growth, 3600, 50, True), ("paris_growth_near", -12800, 27500, None, 2000, 50, True)):
        c = V(x, y, ground(x, y))
        if build:
            build(c)
        p = math.radians(56.0)
        back = distance * math.cos(p)
        eye, target = V(c.x - (back if side else 0), c.y + (0 if side else back), c.z + up + distance * math.sin(p)), V(c.x, c.y, c.z + up)
        jobs.append((name, eye, unreal.MathLibrary.find_look_at_rotation(eye, target)))
    actors().clear_actor_selection_set()
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_set_game_view(True)
    return jobs


def scale_props(x, y, z):
    block(V(x, y, z + 95), (290, 590, 150))
    block(V(x, y, z + 215), (200, 260, 80))
    for n in range(4):
        block(V(x + 260, y - 200 + n * 130, z + 90), (45, 45, 180))


def nest(c, bud=False, closed=False, husk=False, **parameters):
    if husk:
        put("NestHusk", c, **parameters)
        return
    if bud:
        put("NestBud", c, **parameters)
        return
    put("NestBody", c, **parameters)
    for n in range(6):
        yaw = n * 60.0
        r = math.radians(yaw)
        put("NestFlap", c + V(280 * math.cos(r), 280 * math.sin(r), 165), yaw, 0.0 if closed else (-152, -120, -160, -141, -128, -155)[n], **parameters)


def heart(c, opened, **parameters):
    put("HeartBody", c, **parameters)
    put("HeartCore", c + V(0, 0, 560), **parameters)
    for n in range(5):
        yaw = n * 72.0
        r = math.radians(yaw)
        put("HeartShell", c + V(395 * math.cos(r), 395 * math.sin(r), 705), yaw, (-192, -184, -200, -188, -196)[n] if opened else 0.0, **parameters)


def artery(c, cut=False):
    points = [V(c.x + 420 * math.sin(i * 0.55), c.y - 3200 + i * 800, 0) for i in range(9)]
    points = [V(p.x, p.y, ground(p.x, p.y)) for p in points]
    for i in range(8):
        a, b = points[i], points[i + 1]
        before, after = points[max(i - 1, 0)], points[min(i + 2, 8)]
        spline = spawn(unreal.SplineMeshActor, V(0, 0, 0), rot())
        component = spline.get_component_by_class(unreal.SplineMeshComponent)
        component.set_mobility(unreal.ComponentMobility.MOVABLE)
        component.set_static_mesh(unreal.load_asset(ROOT + "Meshes/SM_PD_ArterySegment" + ("_B" if i % 3 == 1 else "")))
        ta = (b - before) * (0.5 if i else 1.0)
        tb = (after - a) * (0.5 if i < 7 else 1.0)
        component.set_start_and_end(a, ta, b, tb, True)
        tune(component, {"PulseOrigin": (points[8].x, points[8].y, points[8].z, 0)})
    put("ArteryWeakSpot", points[4], 90)
    put("ArteryStump", points[8] + V(500, 300, 0), 60)


def scene_list():
    """name, centre, builder, [(shot, target height, distance)]"""
    def small(c):
        for k, (name, x, y) in enumerate((("Boil", 0, -900), ("Pustules_A", 0, -520), ("Pustules_B", 0, -250), ("Tendril", 0, 20), ("VeinFan_A", 300, 400), ("VeinFan_B", -300, 400))):
            put(name, V(c.x + x, c.y + y, ground(c.x + x, c.y + y)), 90 if "Fan" in name else 0)
        for name, y in (("Skirt_A", -700), ("Skirt_B", -200)):
            z = ground(c.x + 600, c.y + y)
            block(V(c.x + 615, c.y + y, z + 150), (30, 460, 300))
            put(name, V(c.x + 600, c.y + y, z), 180)
        scale_props(c.x - 700, c.y - 300, c.z)

    def row(c, build):
        for k, y in enumerate((-1200, 0, 1200)):
            at = V(c.x, c.y + y, ground(c.x, c.y + y))
            block(V(at.x, at.y, at.z - 47), (480, 480, 100), dark=True)
            build(k, at)
        scale_props(c.x - 950, c.y - 300, c.z)

    return [
        ("nests", lambda c: row(c, lambda k, at: nest(at, bud=k == 0, husk=k == 2)), [("", 100, 4200), ("_near", 100, 2400)]),
        ("nestmorph", lambda c: row(c, lambda k, at: (nest(at, closed=True) if k == 0 else nest(at, Morph=1.0, closed=True) if k == 1 else nest(at, husk=True, Morph=1.0, Wither=0.3))), [("", 100, 4200)]),
        ("heart", lambda c: (heart(c, False), scale_props(c.x - 1150, c.y - 300, c.z)), [("", 300, 4600), ("_far", 300, 7000)]),
        ("heartopen", lambda c: (heart(c, True), scale_props(c.x - 1150, c.y - 300, c.z)), [("", 300, 4600), ("_near", 500, 2600)]),
        ("hearthusk", lambda c: (put("HeartHusk", c), scale_props(c.x - 1150, c.y - 300, c.z)), [("", 100, 4600)]),
        ("artery", lambda c: (artery(c), scale_props(c.x - 1000, c.y - 300, c.z)), [("", 50, 4200), ("_near", 50, 2000), ("_near2", 50, 2000), ("_lod1", 50, 2000)]),
        ("small", small, [("", 50, 2600)]),
    ]


PROBED = ("NestBody", "HeartBody", "HeartCore", "ArterySegment", "ArterySegment_B", "ArteryWeakSpot", "ArteryStump", "Boil", "NestHusk", "HeartHusk")


def probe_place():
    S["probes"] = [(name, put(name, V(-40000 + 4000 * n, 40000, 5000))) for n, name in enumerate(PROBED)]


def probe_shoot():
    """Shots from 24 sides at the lower part of each body, against the simple hulls, some seconds after placing."""
    for name, a in S["probes"]:
        origin, extent = a.get_actor_bounds(False)
        at = a.get_actor_location()
        hits, others = 0, set()
        for k in range(24):
            yaw = math.radians(k * 15)
            aim = V(origin.x, origin.y, at.z + (0 if name == "HeartCore" else 40))
            start = V(aim.x + 1900 * math.cos(yaw), aim.y + 1900 * math.sin(yaw), aim.z + 300)
            hit = unreal.SystemLibrary.line_trace_single(world(), start, aim, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
            if hit and hit.to_tuple()[9] == a:
                hits += 1
            elif hit:
                others.add(str(hit.to_tuple()[9]))
        log("hulls %s stop %d of 24 shots %s" % (name, hits, sorted(others)[:2] or ""))


def place():
    log("map " + world().get_path_name())
    spot = 0
    for name, build, shots in scene_list():
        x, y = -4000.0 + 4000.0 * (spot // 3), -4500.0 + 4500.0 * (spot % 3)
        spot += 1
        if ONLY and name not in ONLY:
            continue
        c = V(x, y, ground(x, y))
        build(c)
        for suffix, up, distance in shots:
            p = math.radians(56.0)
            target = V(c.x, c.y, c.z + up)
            eye = V(c.x - distance * math.cos(p), c.y, c.z + up + distance * math.sin(p))
            S["jobs"].append((name + suffix, eye, unreal.MathLibrary.find_look_at_rotation(eye, target)))
    first = list(S["jobs"])
    for variant in [v for v in os.environ.get("PO_VARIANTS", "").split(",") if v]:
        S["jobs"].append(("*" + variant, None, None))
        S["jobs"] += [(j[0] + "__" + variant, j[1], j[2]) for j in first if j[0] in VARIED]
    if not ONLY or "paris" in ONLY:
        S["jobs"] += [("*paris", None, None)]
    material = unreal.load_asset(ROOT + "Materials/Organisms/M_PD_Organism")
    st = unreal.MaterialEditingLibrary.get_statistics(material)
    S["cost"] = dict(vs=st.num_vertex_shader_instructions, ps=st.num_pixel_shader_instructions, samplers=st.num_samplers,
                     uv_scalars=st.num_uv_scalars)
    log("cost %s" % S["cost"])
    log("wpo " + unreal.NomadicDeployEditorLibrary.describe_world_position_offset(material))
    actors().clear_actor_selection_set()
    for command in ("ShowFlag.Selection 0", "r.ScreenPercentage 100", "r.TextureStreaming 0"):
        unreal.SystemLibrary.execute_console_command(world(), command)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_set_game_view(True)


def tick(delta):
    S["t"] += delta
    if S["busy"] or S["phase"] == "done":
        return
    S["busy"] = True
    try:
        wait = S["t"] - S["mark"]
        if S["phase"] == "load" and S["t"] > 10:
            place()
            probe_place()
            S["phase"], S["mark"] = "settle", S["t"]
        elif S["phase"] == "settle" and wait > 12:
            probe_shoot()
            S["phase"], S["n"], S["i"] = "shoot", -200, 0
        elif S["phase"] == "shoot":
            if S["i"] >= len(S["jobs"]):
                json.dump({"log": S["log"], "cost": S.get("cost")}, open(OUT + "look.json", "w"), indent=1)
                S["phase"] = "done"
                log("ALL DONE")
                unreal.SystemLibrary.quit_editor()
                return
            name, eye, look = S["jobs"][S["i"]]
            n = S["n"]
            if name.startswith("*"):
                if name == "*paris":
                    log("DONE test map")
                    S["jobs"][S["i"] + 1:] = place_paris()
                    S["n"] = -400
                else:
                    vary(name[1:])
                    S["n"] = -60
                S["i"] += 1
                return
            if n == 0 or n == -200:
                unreal.SystemLibrary.execute_console_command(world(), "r.ForceLOD %d" % (1 if name.endswith("_lod1") else -1))
            if n in (-400, -200, -60, 0):
                unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(eye, look)
            if DRY:
                log("dry " + name)
                S["n"], S["i"] = 0, S["i"] + 1
                return
            if n in (-100, -20, 50):
                unreal.AutomationLibrary.finish_loading_before_screenshot()
            if n == 90:
                unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + TAG + "_" + name + ".png")
            S["n"] += 1
            if S["n"] > 115:
                S["n"], S["i"] = 0, S["i"] + 1
    except Exception as error:
        import traceback
        log("ERROR " + traceback.format_exc())
        S["phase"] = "done"
        unreal.SystemLibrary.quit_editor()
    finally:
        S["busy"] = False


S["handle"] = unreal.register_slate_post_tick_callback(tick)

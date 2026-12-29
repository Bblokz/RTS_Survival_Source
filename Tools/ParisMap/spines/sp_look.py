"""Pictures of the spines of the Purple Death: every phase of the movement from the game camera (56 degrees down) at scalability 3.

Runs in sp_look.sh. Each scene is drawn as in the game (instances with custom data 0 = PoseFrame, 1 = Wither), photographed and removed; no map is saved.
SP_SHOTS=scythe_cut,quill_up limits the scenes, SP_TAG names the pictures. Scenes that start with paris_ stand in the light of Coop_Paris (loaded, never saved).
Output: Saved/Paris/death2/models/look/<SP_TAG>_<scene>.png
"""
import math
import os
import traceback

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/death2/models/look/"
MESHES = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Meshes/SM_PD_"
PANZER = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G"
SOLDIER = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Skeletons/PostApocalyptic/Mesh/SK_PostApoSoldier"
CLOTH = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Skeletons/PostApocalyptic/Material/M_ScavengerNoCamo"
IDLE = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/Idle/Idle_Rifle_Hip"
ORGANISM = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Materials/Organisms/M_PD_Organism"
PARIS = (-13950.0, 27500.0)                             # crossing of paths, 11 m from the Player Start
DRY = bool(os.environ.get("SP_DRY"))
TAG = os.environ.get("SP_TAG", "u1")
ONLY = [s for s in os.environ.get("SP_SHOTS", "").split(",") if s]
NEXT = "D:/UE5Projects/RTS_Survival/Saved/Paris/death2/models/next_shots.txt"          # names of scenes: changes a run that already waits in the queue
if os.path.exists(NEXT) and not DRY:
    ONLY = open(NEXT).read().replace("\n", ",").split(",")
S = {"t": 0.0, "mark": 0.0, "phase": "load", "busy": False, "made": [], "jobs": [], "n": 0}
V = unreal.Vector
os.makedirs(OUT, exist_ok=True)


def log(text):
    unreal.log("SPLOOK " + str(text))


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def ground(x, y):
    hit = unreal.SystemLibrary.line_trace_single(world(), V(x, y, 20000), V(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit else 0.0


def spawn(cls, at, yaw=0.0):
    a = unreal.MissionMapTestLibrary.map_test_spawn_actor(world(), cls, at, unreal.Rotator(roll=0, pitch=0, yaw=yaw))
    S["made"].append(a)
    return a


def spine(name, x, y, frame=0.0, yaw=0.0, wither=0.0, up=0.0, size=1.0):
    """One instance, exactly as the subsystem draws it."""
    a = spawn(unreal.StaticMeshActor, V(x, y, ground(x, y) + up))
    a.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    parent = sds.k2_gather_subobject_data_for_instance(a)[0]
    handle, _ = sds.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=parent, new_class=unreal.InstancedStaticMeshComponent))
    c = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle))
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_static_mesh(unreal.load_asset(MESHES + name))
    c.set_editor_property("num_custom_data_floats", 2)
    c.set_cast_shadow(name in ("Tusk", "Scythe", "Quill"))
    index = c.add_instance(unreal.Transform(V(0, 0, 0), unreal.Rotator(roll=0, pitch=0, yaw=yaw), V(size, size, size)))
    c.set_custom_data_value(index, 0, float(frame), True)
    c.set_custom_data_value(index, 1, float(wither), True)
    return c, index


def body(name, x, y, yaw=0.0, up=0.0, **parameters):
    a = spawn(unreal.StaticMeshActor, V(x, y, ground(x, y) + up), yaw)
    c = a.static_mesh_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_static_mesh(unreal.load_asset(name if name.startswith("/") else MESHES + name))
    for index in range(c.get_num_materials() if parameters else 0):
        m = c.create_dynamic_material_instance(index, c.get_material(index))
        for key, value in parameters.items():
            m.set_scalar_parameter_value(key, value)


def cord(points, grow=1.0, wither=0.0, old=False, **look):
    """Spline pieces of about 4 m with a knot at both ends."""
    points = [V(x, y, ground(x, y)) for x, y in points]
    last = len(points) - 1
    for i in range(last):
        a, b = points[i], points[i + 1]
        actor = spawn(unreal.SplineMeshActor, V(0, 0, 0))
        c = actor.get_component_by_class(unreal.SplineMeshComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        c.set_static_mesh(unreal.load_asset(MESHES + "RootCord" + ("_B" if i % 2 else "")))
        c.set_start_and_end(a, (b - points[max(i - 1, 0)]) * (.5 if i else 1.0), b, (points[min(i + 2, last)] - a) * (.5 if i < last - 1 else 1.0), True)
        m = c.create_dynamic_material_instance(0, unreal.load_asset(ORGANISM) if old else c.get_material(0))
        if old:                                                                # the look before 26 Dec 08:46, for comparison
            own = c.static_mesh.get_material(0)
            for key in ("NormalMap", "MaskMap"):
                m.set_texture_parameter_value(key, own.get_texture_parameter_value(key) if hasattr(own, "get_texture_parameter_value") else unreal.MaterialEditingLibrary.get_material_instance_texture_parameter_value(own, key))
            for key in ("FleshColor", "VesselColor", "GlowColor"):
                m.set_vector_parameter_value(key, unreal.MaterialEditingLibrary.get_material_instance_vector_parameter_value(own, key))
            for key, value in (("SwellAmount", 7.0), ("RoughnessFlesh", .42), ("RoughnessVessel", .21)):
                m.set_scalar_parameter_value(key, value)
        for key, value in look.items():
            m.set_scalar_parameter_value(key, value)
        m.set_vector_parameter_value("PulseOrigin", unreal.LinearColor(points[last].x, points[last].y, points[last].z, 0))
        m.set_scalar_parameter_value("GrowIn", grow)
        m.set_scalar_parameter_value("Wither", wither)
    for a, b in ((points[0], points[1]), (points[last], points[last - 1])):
        body("RootKnot", a.x, a.y, math.degrees(math.atan2(a.y - b.y, a.x - b.x)), GrowIn=grow, Wither=wither)


def men(x, y, count=1):
    for n in range(count):
        px, py = x + (n % 2) * 110, y + n * 130
        c = spawn(unreal.SkeletalMeshActor, V(px, py, ground(px, py)), 180 + 25 * n).skeletal_mesh_component
        c.set_skeletal_mesh_asset(unreal.load_asset(SOLDIER))
        c.set_material(0, unreal.load_asset(CLOTH))
        c.set_editor_property("animation_mode", unreal.AnimationMode.ANIMATION_SINGLE_NODE)
        c.set_update_animation_in_editor(True)
        c.play_animation(unreal.load_asset(IDLE), True)


def scale_things(x, y):
    tank = spawn(unreal.EditorAssetLibrary.load_blueprint_class(PANZER), V(x, y, ground(x, y) + 5), 20)
    log("tank %s" % (tank and tank.get_name()))
    men(x + 100, y + 500, 3)


# ---------------------------------------------------------------------------------------------- scenes: x grows upward in the picture, y to the right
def strip(name, frames, step, row, columns=4, yaw=0.0):
    def build(cx, cy):
        rows = (len(frames) + columns - 1) // columns
        for n, f in enumerate(frames):
            spine(name, cx + row * ((rows - 1) / 2 - n // columns), cy + step * (n % columns - (columns - 1) / 2), f, yaw)
    return build


def kinds(cx, cy):
    """The sheet: the four kinds, a Panzer IV and soldiers."""
    for name, x, y, frame, yaw in (("Lancet_A", 330, -1500, 24, 0), ("Lancet_B", -90, -1330, 24, 40), ("Lancet_C", 280, -1080, 24, 80), ("Tusk", 180, -600, 30, -60), ("Scythe", 250, 450, 48, -120), ("Quill", 120, 1250, 48, -100)):
        small = name.startswith("Lancet")
        spine("Bulge_S" if small else "Bulge_L", cx + x, cy + y, 30 if small else 55, yaw * 1.7)
        spine(name, cx + x, cy + y, frame, yaw)
    scale_things(cx - 420, cy - 250)


def life(cx, cy):
    """What stands together in a fight: nest, cord, root spine, bulge, mound."""
    body("NestBody", cx + 500, cy - 1500)
    cord([(cx + 380, cy - 1230), (cx + 240, cy - 860), (cx + 260, cy - 460), (cx + 80, cy - 110), (cx + 60, cy + 260)])
    spine("Bulge_L", cx + 60, cy + 330, 55)
    spine("Scythe", cx + 60, cy + 330, 48, 160)
    spine("Bulge_L", cx - 500, cy - 700, 45)
    spine("Bulge_S", cx - 700, cy - 100, 24)
    body("Swallowed_Medium", cx + 550, cy + 1250, 30)
    scale_things(cx - 420, cy + 900)


def mounds(cx, cy):
    for n, kind in enumerate(("Light", "Medium", "Heavy")):
        body("Swallowed_" + kind, cx + 420, cy + (n - 1) * 1100, 200)
        body("Swallowed_" + kind, cx - 420, cy + (n - 1) * 1100, 35, GrowIn=1.0, Wither=1.0 if n == 1 else 0.0)


def eaten(cx, cy):
    """What the owner asked for: a tank that the growth has swallowed, next to one that it has not."""
    body("Swallowed_Medium", cx + 100, cy - 480, 150)
    scale_things(cx - 150, cy + 420)
    body("Swallowed_Light", cx + 520, cy + 250, 60)


def root(cx, cy):
    """A root scythe as the game draws it (0.65, with its bulge, the cord ends at its foot) beside a free one."""
    cord([(cx + 250, cy - 1450), (cx + 330, cy - 1050), (cx + 190, cy - 700), (cx + 154, cy - 369)])          # CordFootCm 60 x 0.65 before the middle
    spine("Bulge_L", cx + 150, cy - 330, 55, size=.65)
    spine("Scythe", cx + 150, cy - 330, 48, -120, size=.65)
    spine("Bulge_L", cx + 150, cy + 550, 55)
    spine("Scythe", cx + 150, cy + 550, 48, -120)
    men(cx - 350, cy - 100, 2)


def drowned(cx, cy):
    """The three swallowed tanks close by: is the skin on their flat plates free of stripes?"""
    for n, kind in enumerate(("Light", "Medium", "Heavy")):
        body("Swallowed_" + kind, cx + 60 * (n - 1), cy + (n - 1) * 640, 150 + 40 * n)


CORDS = [dict(old=True), dict(), dict(FilmTiling=1.5), dict(FilmTiling=1.5, Relief=.75), dict(FilmTiling=1.5, Relief=.75, RoughDull=.34, RoughWet=.15, SpecAlive=.25, SpecWet=.45)]


def feeds(cx, cy):
    """The beat as light (BeatGlow of the saved instance): far a living root, middle a calm cord, near a cut one."""
    for n, (wither, look) in enumerate(((0, dict(GlowStrength=1.6)), (0, dict(GlowStrength=1.0)), (1, dict(GlowStrength=1.0)))):
        x = cx + 450 - 420 * n
        cord([(x + 60 * math.sin(k * 1.3), cy - 1000 + 400 * k) for k in range(6)], wither=wither, **look)


def cord_looks(cx, cy):
    """From top to bottom the rows of CORDS: the old look, the wet one as it is, and three settings of it."""
    for n, look in enumerate(CORDS):
        x = cx + 560 - 280 * n
        cord([(x + 60 * math.sin(k * 1.3), cy - 800 + 400 * k) for k in range(5)], **look)


def stumps(cx, cy):
    """Left to right: last frame of Die, then the stump at 0 (must lie exactly the same), 45 and 80. Upper row scythe, lower row quill, tusk below."""
    for n, name in enumerate(("Scythe", "Quill")):
        x = cx + 750 - 1000 * n
        spine(name, x, cy - 1950, 321, wither=1)
        for k, f in enumerate((0, 45, 80)):
            spine(name + "Stump", x, cy - 950 + 1000 * k, f, wither=1)
    for k, f in enumerate((0, 45, 80)):
        spine("TuskStump", cx - 1050, cy - 950 + 700 * k, f, wither=1)


def cords(cx, cy):
    for n, (grow, wither) in enumerate(((1, 0), (.5, 0), (1, .5))):
        x = cx + 500 - 450 * n
        cord([(x + 90 * math.sin(k * 1.3 + n), cy - 1000 + 400 * k) for k in range(6)], grow, wither)
    for n in range(8):
        spine("Needle", cx - 750, cy - 700 + 90 * n, up=120, yaw=n * 12)
        spine("NeedleStuck", cx - 750, cy + 300 + 90 * n, yaw=n * 40)


def lancets(cx, cy):
    strip("Lancet_B", (3, 9, 24, 48), 420, 1)(cx + 230, cy)
    strip("Lancet_C", (3, 9, 24, 48), 420, 1)(cx - 230, cy)


def flicker(cx, cy):
    """Quills at the usual zoom, next to a scythe as the measure for a calm outline. The camera then creeps and they breathe while a row of pictures is taken."""
    S["moving"] = [spine("Quill", cx + 500 * (k % 2), cy - 1500 + 900 * k, 48 + 20 * k, 40 * k) + (48 + 20 * k,) for k in range(3)] + [spine("Scythe", cx, cy + 1500, 48) + (48,)]


FLICKER_SHOTS, FLICKER_STEP = 8, 6                   # pictures, ticks between them


def creep(n, place, distance, up):
    """One tick of the flicker test: 1 cm of camera (a fifth of a pixel at 40 m) and one frame of the idle movement."""
    for c, index, first in S["moving"]:
        c.set_custom_data_value(index, 0, float(first + n), True)
    aim(place[0], place[1] + n, distance, up)


SCENES = [  # name, builder, distance, height of the target
    ("scythe_up", strip("Scythe", (6, 14, 24, 34, 48, 78, 108, 138), 1000, 1100), 3600, 250), ("scythe_cut", strip("Scythe", (186, 204, 207, 208.5, 210, 212, 214, 216), 1700, 1700), 5200, 200),
    ("scythe_end", strip("Scythe", (226, 246, 262, 275, 290, 321), 1500, 1300, 3), 4200, 200),
    ("quill_up", strip("Quill", (6, 14, 24, 34, 48, 78, 108, 138), 850, 950), 3200, 200), ("quill_throw", strip("Quill", (186, 204, 206, 207, 210, 220, 232, 246), 950, 950), 3400, 200),
    ("quill_end", strip("Quill", (256, 270, 285, 321), 1100, 1), 3200, 200),
    ("tusk", strip("Tusk", (3, 6, 10, 15, 30, 55, 68, 78), 550, 650), 2400, 150), ("lancet_a", strip("Lancet_A", (2, 3, 6, 9, 24, 44, 50, 55), 420, 420), 1800, 80),
    ("lancet_bc", lancets, 1800, 80),
    ("bulge_s", strip("Bulge_S", (4, 12, 18, 24, 26, 30, 45, 56), 700, 700), 2600, 0), ("bulge_l", strip("Bulge_L", (6, 20, 34, 45, 48, 51, 55, 70), 1050, 950), 3500, 0),
    ("mounds", mounds, 3200, 80), ("stumps", stumps, 4200, 0), ("cords", cords, 2600, 0),
    ("flicker", flicker, 4000, 200), ("flicker_far", flicker, 6000, 200),
    ("kinds", kinds, 3400, 150), ("life", life, 3400, 100),
    ("paris_kinds", kinds, 3400, 150), ("paris_life", life, 3400, 100), ("paris_kinds_near", kinds, 1900, 150),
    ("paris_eaten", eaten, 3200, 80), ("paris_eaten_near", eaten, 1900, 80),
    ("paris_root", root, 2200, 120), ("paris_root_far", root, 3400, 120), ("paris_drowned", drowned, 1300, 60), ("paris_cords", cord_looks, 1700, 40), ("paris_cords_far", cord_looks, 3400, 40), ("paris_feeds", feeds, 1900, 40), ("paris_feeds_far", feeds, 3400, 40)]


def aim(cx, cy, distance, up):
    p, z = math.radians(56.0), ground(cx, cy)
    target, eye = V(cx, cy, z + up), V(cx - distance * math.cos(p), cy, z + up + distance * math.sin(p))
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(eye, unreal.MathLibrary.find_look_at_rotation(eye, target))


def game_view():
    """No icons, texts or lines of the editor in the pictures."""
    for a in unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.PlayerStart):
        a.set_is_temporarily_hidden_in_editor(True)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_set_game_view(True)
    for flag in ("Grid", "Bounds", "Splines", "BillboardSprites", "Selection"):
        unreal.SystemLibrary.execute_console_command(world(), "ShowFlag.%s 0" % flag)


def settings():
    for command in ("scalability 3", "ShowFlag.Selection 0", "r.ScreenPercentage 100", "r.Streaming.PoolSize 4000"):
        unreal.SystemLibrary.execute_console_command(world(), command)
    unreal.get_editor_subsystem(unreal.EditorActorSubsystem).clear_actor_selection_set()
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_set_game_view(True)


def hulls():
    """What can be shot, in the idle pose, for shots from 24 sides against the simple hulls."""
    rows = []
    for k, (name, height) in enumerate((("Scythe", 150), ("Quill", 200), ("Tusk", 120))):
        body(name, -40000 + 4000 * k, 40000, up=5000)
        rows.append((name, height, S["made"][-1]))
    return rows


def shoot(rows):
    for name, height, a in rows:
        at, hits = a.get_actor_location(), 0
        for k in range(24):
            q = math.radians(k * 15)
            hit = unreal.SystemLibrary.line_trace_single(world(), V(at.x + 1500 * math.cos(q), at.y + 1500 * math.sin(q), at.z + height + 150), V(at.x, at.y, at.z + height),
                                                         unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
            hits += bool(hit and hit.to_tuple()[9] == a)
        log("hulls %s stop %d of 24 shots" % (name, hits))


MATERIALS = ["M_PD_Spine", "M_PD_Organism"] + ["MI_PD_" + n for n in ("Lancet_A", "Lancet_B", "Lancet_C", "Tusk", "Scythe", "Quill", "Bulge_S", "Bulge_L", "ScytheStump", "QuillStump", "TuskStump", "Needle",
                                                                          "RootCord", "RootCord_B", "RootKnot", "Swallowed_Light", "Swallowed_Medium", "Swallowed_Heavy")]


def compile_all():
    """Every material on a ball in front of the camera, so that each one is compiled for this graphics card. sp_look.sh counts the errors in the log."""
    ball = unreal.load_asset("/Engine/BasicShapes/Sphere")
    for n, name in enumerate(MATERIALS):
        a = spawn(unreal.StaticMeshActor, V(500 * (n // 5), 300 * (n % 5) - 600, 300))
        a.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        a.static_mesh_component.set_static_mesh(ball)
        a.static_mesh_component.set_material(0, unreal.load_asset("/Game/RTS_Survival/Environment/PurpleDeathGrowth/Materials/Organisms/" + name))
    aim(700, 0, 3000, 200)


def clear():
    for a in S["made"]:
        if a:
            a.destroy_actor()
    S["made"] = []


def tick(delta):
    S["t"] += delta
    if S["busy"] or S["phase"] == "done":
        return
    S["busy"] = True
    try:
        wait = S["t"] - S["mark"]
        if S["phase"] == "load" and S["t"] > 10:
            settings()
            S["hulls"] = hulls()
            compile_all()
            unreal.AutomationLibrary.finish_loading_before_screenshot()
            S["jobs"] = [s for s in SCENES if not ONLY or s[0] in ONLY]
            S["phase"], S["mark"] = "probe", S["t"]
        elif S["phase"] == "probe" and wait > 6:
            unreal.AutomationLibrary.finish_loading_before_screenshot()
            log("compile: %d materials drawn" % len(MATERIALS))
            shoot(S["hulls"])
            clear()
            S["phase"], S["n"] = "shots", 0
        elif S["phase"] == "shots":
            if not S["jobs"]:
                S["phase"] = "done"
                log("ALL DONE")
                unreal.SystemLibrary.quit_editor()
                return
            name, build, distance, up = S["jobs"][0]
            paris, n = name.startswith("paris"), S["n"]
            place = PARIS if paris else (0.0, 0.0)
            if n == 0:
                if paris and not S.get("paris"):
                    S["paris"] = True
                    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/RTS_Survival/Maps/COOP/Coop_Paris")
                    settings()
                    aim(*place, distance, up)
                    S["n"] = -300
                    return
                build(*place)
                aim(*place, distance, up)
                game_view()
                unreal.get_editor_subsystem(unreal.EditorActorSubsystem).clear_actor_selection_set()
                if DRY:
                    if name.startswith("flicker"):
                        creep(5, place, distance, up)
                    log("dry %s, %d actors" % (name, len(S["made"])))
                    clear()
                    S["jobs"].pop(0)
                    return
            if n in (-100, 20, 60, 110):
                unreal.AutomationLibrary.finish_loading_before_screenshot()
            last = 175
            if name.startswith("flicker"):
                last = 150 + FLICKER_SHOTS * FLICKER_STEP + 20
                if 150 <= n < 150 + FLICKER_SHOTS * FLICKER_STEP:
                    creep(n - 150, place, distance, up)
                    if (n - 150) % FLICKER_STEP == 0:
                        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + TAG + "_%s_%d.png" % (name, (n - 150) // FLICKER_STEP))
                if n == last:
                    log("pictures " + name)
            elif n == 150:
                unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + TAG + "_" + name + ".png")
                log("picture " + name)
            S["n"] += 1
            if S["n"] > last:
                clear()
                S["jobs"].pop(0)
                S["n"] = 0
    except Exception:  # noqa: BLE001
        log("ERROR " + traceback.format_exc())
        S["phase"] = "done"
        unreal.SystemLibrary.quit_editor()
    finally:
        S["busy"] = False


S["handle"] = unreal.register_slate_post_tick_callback(tick)

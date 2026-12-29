"""Pictures of the living things in Unreal: Blueprints in memory over RTS_ToCopyMap (loaded, never saved), light rig 2, the player's camera, two moments of the loop.
    bash pics.sh        Env SHOTS = parts of names, joined by +.  -> V:/RR_Velbert/living/ue/<name>.png"""
import copy
import json
import os
import sys
import traceback

import unreal

sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain", "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/living"]
import vel_light    # noqa: E402
import vel_pics     # noqa: E402
import kinds as K   # noqa: E402

OUT, Z0 = "V:/RR_Velbert/living/ue/", 40000.0
HOME = "/Game/RTS_Survival/Blueprints/Environment/Velbert/"
SUB = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
WANT = [q for q in os.environ.get("SHOTS", "").split("+") if q]
# groups of what one meets together; (kind, x north, y east, yaw, height over the ground)
GROUPS = {
    "lie_a": [("FurnaceDrum", 0, -420, 0, 0), ("WeldArc", 60, -60, 0, 0), ("SwingLamp", -120, 330, 0, 0), ("TarFire", 420, 120, 0, 0), ("SparkStack", 480, -330, 0, 0)],
    "lie_b": [("CanvasWall", 0, -330, 0, 0), ("FeltFlap", 0, 60, 0, 190), ("TarpPile", -60, 420, 80, 0), ("DeadLamp", 420, 60, 0, 0)],
    "works_a": [("TripHammer", 120, 60, 0, 150), ("MillWheel", -780, -120, 0, 235), ("Forge", 420, 520, 0, 0)],
    "works_b": [("ChainHoist", 60, -480, 0, 0), ("TestEngine", 0, 0, 0, 0), ("Grindstone", -40, 420, 0, 0)],
    "heath_a": [("FlareChute", 0, -420, 0, 0), ("FoilSnag", -120, 60, 0, 0), ("Owl", 60, 330, 0, 0), ("FieldGate", 380, 260, 0, 0)],
    "heath_b": [("BirdScarer", 0, -420, 0, 0), ("EmberStump", -80, 0, 0, 0), ("WoodShed", 40, 420, 0, 0), ("TelegraphPole", 460, -60, 0, 0)],
    "guns": [("SearchBeam", 0, -250, 0, 221), ("LocatorHorns", 0, 350, 0, 190), ("Shutter", -200, 60, 0, 120), ("DriftAsh", 0, 0, 0, 0)],
    "warm": [("WarmSteam", 0, 0, 0, 0), ("Bats", 100, 300, 0, 200), ("DriftFluff", 0, 0, 0, 0), ("DriftLeaves", -300, -300, 0, 0)],
}
S, KEEP, RUNNING, LISTED = dict(t=0, defer=None, done=False), [], set(), set()


def say(m):
    unreal.log_warning("VELLIV " + m)


def spawn(name, x, y, yaw=0.0, up=0.0):
    a = SUB.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(HOME + "Living/BP_VEL_LIV_" + name), unreal.Vector(x, y, Z0 + up), unreal.Rotator(0, 0, yaw))
    KEEP.append(a)
    return a


def smoke(ticks, spots, reach=5000.0, start=False):
    """The editor does not run effects by itself: run every visible one near the spots forward, 0.1 s a tick. Started once (or with start=True: what has been out of view is stopped by the engine), then never reset, so two pictures show the same smoke."""
    seen = started = 0
    for a in SUB.get_all_level_actors():
        at = a.get_actor_location()
        if not any(abs(at.x - x) < reach and abs(at.y - y) < reach for x, y in spots):
            continue
        for c in a.get_components_by_class(unreal.NiagaraComponent):
            if c.is_visible() and (c.get_editor_property("auto_activate") or not a.get_actor_label().startswith("VEL_LIV_")) and not a.is_temporarily_hidden_in_editor():
                seen += 1
                if start or c.get_name() + a.get_name() not in RUNNING:
                    RUNNING.add(c.get_name() + a.get_name())
                    started += 1
                    c.activate(True)
                    c.advance_simulation(100, 0.1)
                else:
                    c.advance_simulation(ticks, 0.1)
    say("smoke: %d effects near, %d started, %d ticks" % (seen, started, ticks))


def ground(x, y, n, m, base=[]):  # noqa: B006
    for i in range(-n, n + 1):
        for j in range(-m, m + 1):
            a = SUB.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x + 700 * i, y + 700 * j, Z0), unreal.Rotator(0, 0, 90 * ((i * 7 + j * 3) % 4)))
            a.set_actor_scale3d(unreal.Vector(7, 7, 1))
            c = a.static_mesh_component
            c.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Plane"))
            if not base:
                path = HOME + "Decoy/Materials/MI_VEL_Decoy_Ground"
                if unreal.EditorAssetLibrary.does_asset_exist(path):
                    d = c.create_dynamic_material_instance(0, unreal.load_asset(path))
                    d.set_texture_parameter_value("BaseTex", unreal.load_asset(HOME + "Terrain/Textures/T_VEL_Grass_D"))
                    d.set_texture_parameter_value("NormalTex", unreal.load_asset("/Engine/EngineMaterials/DefaultNormal"))
                    d.set_scalar_parameter_value("DitherAmount", 0.0)
                    d.set_scalar_parameter_value("Wear", 1.27)
                else:
                    d = unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial")
                base.append(d)
            c.set_material(0, base[0])


def build():
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/RTS_Survival/Maps/ToCopy/RTS_ToCopyMap")
    vel_light.apply()
    say("light faults %s" % vel_light.faults())
    day = copy.deepcopy(vel_light.PLAN)
    day["moon"].update(intensity_lux=6.0, color=[1.0, .96, .90])
    day["sky"].update(intensity=2.2, color=[1.0, .95, .86])
    jobs, clock = [], unreal.SystemLibrary.execute_console_command
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world

    def job(name, at, arm, second, pitch=57, up=100, light=None):
        if WANT and not any(q in name for q in WANT):
            return

        def before():
            vel_light.apply(light)
            clock(world(), "r.Test.OverrideTimeMaterialExpressions %.2f" % second)
            smoke(10, [at], 3000.0)
        jobs.append((OUT + name + ".png",) + vel_pics.orbit(at[0], at[1], Z0 + up, arm, pitch, 0) + (before,))
    for i, (group, things) in enumerate(GROUPS.items()):
        at = (0.0, 9000.0 * (i - 3))
        ground(at[0], at[1], 6, 6)
        for name, x, y, yaw, up in things:
            spawn(name, at[0] + x, at[1] + y, yaw, up)
        job(group + "_1", at, 1500, 26.0)
        job(group + "_2", at, 1500, 27.1)
        job(group + "_usual", at, 3000, 26.0)
        job("day_" + group, at, 1300, 26.0, light=day)
    at = (0.0, 9000.0 * (len(GROUPS) - 3))                  # the place after the last group
    ground(at[0], at[1], 6, 6)
    x = 0.0
    for k, name in enumerate(["TrainEngine", "TrainLadle", "TrainIngots", "TrainCovered"] + ["TrainEngineWreck", "TrainLadleWreck", "TrainIngotsWreck", "TrainCoveredWreck"]):
        a = SUB.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(at[0] + (250 if k < 4 else -350), at[1] + 420 * (k % 4 - 1.5), Z0 + 4), unreal.Rotator(0, 0, 60 if k < 4 else 35))
        a.static_mesh_component.set_static_mesh(unreal.load_asset(HOME + "Living/Meshes/SM_VEL_LIV_" + name))
        for slot in (19, 20):
            a.static_mesh_component.set_custom_primitive_data_float(slot, 1.0 if k < 4 else 0.0)
        KEEP.append(a)
    fire = SUB.spawn_actor_from_class(unreal.NiagaraActor, unreal.Vector(at[0] - 350, at[1] - 210, Z0 + 60), unreal.Rotator(0, 0, 0))
    fire.get_component_by_class(unreal.NiagaraComponent).set_asset(unreal.load_asset(HOME + "Living/Fx/NS_VEL_LIV_TrainFire"))
    KEEP.append(fire)
    job("train_1", at, 1700, 26.0)
    job("train_usual", at, 3000, 26.0)
    job("day_train", at, 1600, 26.0, light=day)
    return jobs


# on the real map, with the buildings of the other packages: name, north, east, arm
PLACES = (("map_lie1", -1500, -11500, 3000), ("map_lie1_wide", -400, -10800, 5200), ("map_lie2", 3600, 9800, 3000), ("map_lie3", 10200, 31000, 3000), ("map_works", -6300, -26000, 3000), ("map_works_wide", -6200, -30500, 5200),
          ("map_guns", 23100, -16700, 3000), ("map_village", -10600, -33800, 3000), ("map_heath", -14000, -6000, 3000), ("map_warm", -25200, -19000, 3000), ("map_stumps", 11000, -29000, 3000), ("map_start", -21000, -29600, 3000),
          ("map_field", -14000, 12000, 3000), ("map_east", 2000, 22000, 3000), ("map_north", 20000, 6000, 3000),
          ("r7_foil_a", -23600, -22000, 3000), ("r7_foil_near", -23700, -22000, 1500), ("r7_foil_b", -13600, 12900, 3000), ("r7_road", -12100, -18100, 3000), ("r7_lamp", -12900, -18950, 1500), ("r7_inn", -10500, -32300, 3000),
          ("r7_train", 3000, 5600, 5200))


STATES = {"lit": (1, 2, 0), "start": (0, 0, 0), "dark": (0, 1, 1), "fallen": (2, 3, 2)}          # state of the lies, their dummies, the mills
RULE_VIEWS = ("map_lie1", "map_lie1_wide", "map_lie3", "map_works", "map_works_wide")


def set_states(name, mine=True):
    """Lies, dummies and mills by their own switch, my followers by the look that kinds.py gives for that state. mine=False: without any of my things."""
    import vel_living_place as place
    from vel_common import all_actors
    if name == "paler":                                                               # as lit, with the trial steam and stump smoke
        for a in all_actors():
            for c in a.get_components_by_class(unreal.NiagaraComponent) if a.get_actor_label().startswith(("VEL_LIV_WarmSteam", "VEL_LIV_EmberStump")) else ():
                trial = c.get_asset().get_path_name().split(".")[0].replace("/Living/Fx/", "/Living_Work/Fx/") if c.get_asset() else ""
                if unreal.EditorAssetLibrary.does_asset_exist(trial):
                    c.set_asset(unreal.load_asset(trial), True)
                else:
                    say("no trial effect " + trial)
        name = "lit"
    lie, dummy, mill = STATES[name]
    want = {}
    for a in all_actors():
        for tag in (str(t) for t in a.tags):
            state = {"VEL_Lie_": lie, "VEL_Dumm": dummy, "VEL_Mill": mill}.get(tag[:8])
            if state is not None:
                want[tag] = state
                a.call_method("SetVelbertState", args=(state, True))
    for a in all_actors():
        if not a.get_actor_label().startswith("VEL_LIV_"):
            continue
        a.set_is_temporarily_hidden_in_editor(not mine)
        if isinstance(a, unreal.VelbertDecoyTrain):
            place.dress(a, (True, True, True, False, 1.0 if name == "lit" else 0.0, 0.0))
            continue
        tag = str(a.get_editor_property("follow_tag"))
        table = K.looks(a.get_class().get_name()[11:-2], tag)
        if table and tag in want:
            place.dress(a, table[want[tag]])
            for c in a.get_components_by_class(unreal.NiagaraComponent):
                c.set_visibility(table[want[tag]][3])                             # on this copy only: what no longer burns leaves no old smoke in the picture
    say("states %s, mine %s: %d hosts" % (name, mine, len(want)))


def burning(state):
    """What still burns or shines in this state, on the whole map and of every owner -> living/ue/burning_<state>.json (lights and effects by component, and where every actor stands, for dark_names.py)."""
    from vel_common import all_actors
    rows, stands = [], []
    for a in all_actors():
        at, label, kind = a.get_actor_location(), a.get_actor_label(), a.get_class().get_name()
        hidden = a.is_temporarily_hidden_in_editor() or a.get_editor_property("hidden")
        stands.append((label, kind, round(at.x), round(at.y), round(at.z)))
        for c in a.get_components_by_class(unreal.SceneComponent):
            light = isinstance(c, unreal.LightComponent)
            if hidden or not (light or isinstance(c, unreal.NiagaraComponent)) or not c.is_visible() or c.get_editor_property("hidden_in_game"):
                continue
            p = c.get_world_location()
            power = float(c.get_editor_property("intensity")) if light else None
            if light and power <= 0.0:
                continue
            what = c.get_class().get_name() if light else str(c.get_asset().get_name() if c.get_asset() else "no effect")
            rows.append((label, kind, c.get_name(), what, power, None if light else bool(c.get_editor_property("auto_activate")), round(p.x), round(p.y), round(p.z)))
    json.dump({"burning": rows, "stands": stands}, open(OUT + "burning_%s.json" % state, "w"))
    say("burning %s: %d lights, %d effects" % (state, sum(q[4] is not None for q in rows), sum(q[4] is None for q in rows)))


def map_jobs():
    """Second half of the batch: Ger_Velbert as it is saved, its own light, everybody's lists and place.py on it. Never saved."""
    import hosts
    import vel_common as pc
    import vel_living_place as place
    pc.MAP_PATH = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Living_Scratch"          # oncopy.sh made it
    pc.open_map()
    pc.load_layout()
    hosts.others({})
    say("placed %d" % len(place.run(pc.world())))
    jobs, views = [], []
    for name, x, y, arm in PLACES:
        if not WANT or any(q in name for q in WANT):
            views.append((name, vel_pics.orbit(x, y, pc.ground_z(x, y) + 100, arm, 58, 0)))
    spots = {n: (x, y) for n, x, y, _ in PLACES}

    def series(name, camera, state, shots):
        """shots: (end of the file name, second of the loop, with my things).  The effects sleep beyond 150 m from the camera and need some seconds to fill the air: so first the camera goes
        there, then they are started, then they get time, then the pictures count."""
        spot, mine_now = spots[name], [None]

        def step(tail, second, mine, ticks, start=False):
            def before():
                unreal.SystemLibrary.execute_console_command(pc.world(), "r.Test.OverrideTimeMaterialExpressions %.2f" % second)
                if mine_now[0] != mine:
                    set_states(state, mine)
                    mine_now[0] = mine
                    if mine and state in STATES and state not in LISTED:
                        LISTED.add(state)
                        burning(state)
                smoke(ticks, [spot], 5000.0, start=start)
            jobs.append((OUT + "%s%s.png" % (name, tail),) + camera + (before,))
        step("_warm", shots[0][1], shots[0][2], 1)
        for n, (tail, second, mine) in enumerate(shots):
            if n == 0 or mine != shots[n - 1][2]:
                step("_warm", second, mine, 1, True)
                step("_warm", second, mine, 40)
            step(tail, second, mine, 9)
    for name, camera in views:                                                       # motion_seen.py compares _1 and _2; what also changes without my things is not mine
        series(name, camera, "lit", (("_1", 26.0, True), ("_2", 26.9, True), ("_1_without", 26.0, False), ("_2_without", 26.9, False)))
    for name, camera in views:                                                       # the rule of the mission: an unlit lie and a blacked-out mill stay dark (dark_share.py counts)
        for state in ("start", "dark", "fallen") if name in RULE_VIEWS else ():
            series(name, camera, state, (("_" + state, 26.0, True), ("_%s_without" % state, 26.0, False)))
    for name, camera in views:
        if name in ("map_warm", "map_stumps"):
            series(name, camera, "paler", (("_paler_1", 26.0, True), ("_paler_2", 26.9, True), ("_paler_without", 26.0, False)))
    json.dump({name: [list(c) if isinstance(c, (tuple, list)) else str(c) for c in camera] for name, camera in views}, open(OUT + "views.json", "w"))
    return jobs


def tick(delta):
    if S["done"] or S.get("busy"):
        return
    S["t"] += delta
    S["busy"] = True                                    # loading a level ticks the editor from inside
    try:
        if S["defer"] is None and S["t"] > 12:
            S["defer"] = vel_pics.start(build(), warm=420, clock=26)
        elif S["defer"] and not S.get("on_map") and S["defer"]():
            say("KINDS DONE")
            S["on_map"] = True
            jobs = map_jobs()
            S["defer"] = vel_pics.start(jobs, warm=420, clock=26) if jobs else (lambda: True)
        elif S["defer"] and S.get("on_map") and S["defer"]():
            S["done"] = True
            say("PICTURES DONE")
            unreal.SystemLibrary.quit_editor()
    except Exception:  # noqa: BLE001
        say("ERROR " + traceback.format_exc())
        S["done"] = True
        unreal.SystemLibrary.quit_editor()
    finally:
        S["busy"] = False


unreal.register_slate_post_tick_callback(tick)

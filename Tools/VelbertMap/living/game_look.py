"""bash game_look.sh   Steam, stump smoke and (to compare) the fires of lie 1 in the RUNNING game on a copy of the saved map: the engine itself starts and pauses them here, not a script.
Pictures: <view>_g_1/_2 (1.2 s apart), _g_off (these effects hidden), _g_paler_1/_2 (trial colours), _g_back (camera went away and came back). -> V:/RR_Velbert/living/ue/   Saves nothing."""
import json
import math
import os

import unreal as u

OUT = "V:/RR_Velbert/living/ue/"
VIEWS = (("map_lie1", -1500, -11500, 3000.0, ("SparkStack", "TarFire")), ("map_warm", -25200, -19000, 3000.0, ("WarmSteam",)), ("map_stumps", 11000, -29000, 3000.0, ("EmberStump",)))
S = {"i": 0, "wait": 0.0, "world": None, "cam": None, "mine": []}
live = lambda cls: [o for o in u.ObjectIterator(cls) if "Default__" not in o.get_path_name() and "PersistentLevel" in o.get_path_name()]
say = lambda t: u.log_warning("VELLIV GAME " + t)
cmd = lambda t: u.SystemLibrary.execute_console_command(S["world"], t)


def start():
    for plate in u.WidgetLibrary.get_all_widgets_of_class(S["world"], u.W_StartGameWidget, False) or []:
        plate.call_method("OnStartGameButtonClicked")
    u.GameplayStatics.set_game_paused(S["world"], False)


def begin():
    for a in live(u.Actor):                                          # no mission, no films while the pictures are taken (in this game only)
        if a.get_class().get_name() in ("BP_VelbertDirector_C", "BP_MissionManager_C"):
            a.destroy_actor()
    for t in ("ShowFlag.PostProcessMaterial 0", "DisableAllScreenMessages", "ShowFlag.ScreenMessages 0", "showhud"):
        cmd(t)
    S["cam"] = u.MissionMapTestLibrary.map_test_spawn_actor(S["world"], u.CameraActor, u.Vector(-21000, -29600, 4000), u.Rotator())
    S["cam"].camera_component.set_editor_property("constrain_aspect_ratio", False)
    S["cam"].camera_component.set_field_of_view(90.0)
    for a in live(u.Actor):
        for tag in (str(t) for t in a.get_editor_property("tags")):
            if tag.startswith("VEL_Lie_") or tag.startswith("VEL_Dummy_"):
                a.call_method("SetVelbertState", args=(1 if tag.startswith("VEL_Lie_") else 2, True))


def view(x, y, arm):
    hit = u.SystemLibrary.line_trace_single(S["world"], u.Vector(x, y, 1400), u.Vector(x, y, -1500), u.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], u.DrawDebugTrace.NONE, True)
    t = hit.to_tuple() if hit else None
    z = (max(t[4].z, 0.0) if t and t[0] else 0.0) + 100
    S["cam"].set_actor_location(u.Vector(x - arm * math.cos(math.radians(58)), y, z + arm * math.sin(math.radians(58))), False, True)
    S["cam"].set_actor_rotation(u.Rotator(0.0, -58.0, 0.0), True)
    u.GameplayStatics.get_player_controller(S["world"], 0).set_view_target_with_blend(S["cam"], 0.0)


def find(x, y, kinds):
    S["mine"] = [c for a in live(u.VelbertLivingProp) if a.get_class().get_name()[11:-2] in kinds and abs(a.get_actor_location().x - x) < 3200 and abs(a.get_actor_location().y - y) < 3200
                 for c in a.get_components_by_class(u.NiagaraComponent)]


def report(text):
    for c in S["mine"]:
        p, a = c.get_world_location(), c.get_owner()
        middle, half, _r = u.SystemLibrary.get_component_bounds(c)
        say("%s: %s %s active %s paused %s visible %s hidden %s auto %s, at (%.0f, %.0f, %.0f), size of its bounds %.0f x %.0f x %.0f, camera %.0f m" % (
            text, a.get_name(), c.get_asset().get_name() if c.get_asset() else None, c.is_active(), c.is_paused(), c.is_visible(), a.get_editor_property("hidden"), c.get_editor_property("auto_activate"),
            p.x, p.y, p.z, 2 * half.x, 2 * half.y, 2 * half.z, p.distance(S["cam"].get_actor_location()) / 100))


def fresh(x, y, kind):
    """The same Blueprint set anew right in the picture: does it smoke where the saved one does not?"""
    path = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Living/BP_VEL_LIV_%s.BP_VEL_LIV_%s_C" % (kind, kind)
    hit = u.SystemLibrary.line_trace_single(S["world"], u.Vector(x, y, 1400), u.Vector(x, y, -1500), u.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], u.DrawDebugTrace.NONE, True)
    a = u.MissionMapTestLibrary.map_test_spawn_actor(S["world"], u.load_object(None, path), u.Vector(x, y, hit.to_tuple()[4].z if hit else 0.0), u.Rotator())
    S["mine"] += list(a.get_components_by_class(u.NiagaraComponent))
    say("fresh %s at (%.0f, %.0f)" % (kind, x, y))


def free():
    """Without the pause by distance, and started anew."""
    for c in S["mine"]:
        c.set_editor_property("allow_scalability", False)
        c.reinitialize_system()


def paler():
    for c in S["mine"]:
        trial = c.get_asset().get_path_name().split(".")[0].replace("/Living/Fx/", "/Living_Work/Fx/")
        new = u.load_object(None, trial + "." + trial.rsplit("/", 1)[1]) if trial.endswith(("NS_VEL_LIV_Steam", "NS_VEL_LIV_EmberSmoke")) else None
        if new:
            c.set_asset(new, True)
            c.activate(True)


shot = lambda name: cmd('HighResShot 1600x900 filename="%s%s.png"' % (OUT, name))
show = lambda on: [c.set_visibility(on) for c in S["mine"]]
PLAN = [(20.0, start), (12.0, begin), (3.0, lambda: None)]
for n, x, y, arm, kinds in VIEWS if os.environ.get("VEL_LOOK") != "r7" else ():
    PLAN += [(0.1, lambda x=x, y=y, k=kinds: find(x, y, k)), (0.1, lambda n=n: report(n + " from far")), (0.1, lambda x=x, y=y, a=arm: view(x, y, a)), (9.0, lambda n=n: report(n + " near")),
             (0.1, lambda n=n: shot(n + "_g_1")), (1.2, lambda n=n: shot(n + "_g_2")), (1.0, lambda: show(False)), (1.5, lambda n=n: shot(n + "_g_off")), (1.0, lambda: show(True)),
             (0.1, lambda: view(-30000, 40000, 3000.0)), (6.0, lambda n=n: report(n + " gone")), (0.1, lambda x=x, y=y, a=arm: view(x, y, a)), (8.0, lambda n=n: report(n + " back")), (0.1, lambda n=n: shot(n + "_g_back"))]
    if n != "map_lie1":
        PLAN += [(1.0, lambda x=x, y=y, k=kinds[0]: fresh(x + 200, y + 500, k)), (8.0, lambda n=n: report(n + " with a fresh one")), (0.1, lambda n=n: shot(n + "_g_fresh")),
                 (1.0, free), (8.0, lambda n=n: report(n + " without the pause")), (0.1, lambda n=n: shot(n + "_g_free")), (1.0, paler), (9.0, lambda n=n: shot(n + "_g_paler_1")), (1.2, lambda n=n: shot(n + "_g_paler_2"))]
    PLAN += [(1.5, lambda: None)]


TRIAL = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Living_Work/BP_VEL_LIV_%s.BP_VEL_LIV_%s_C"
NEW_VIEWS = (("r7_foil_a", -23600, -22000, 3000.0), ("r7_foil_near", -23700, -22000, 1500.0), ("r7_foil_b", -13600, 12900, 3000.0), ("r7_road", -12100, -18100, 3000.0), ("r7_lamp", -12900, -18950, 1500.0), ("r7_inn", -10500, -32300, 3000.0), ("r7_wire", 12700, -17300, 1500.0), ("r7_tarp", -21500, -15000, 1500.0), ("r7_reeds", -26100, -22700, 1500.0), ("r7_rag", -6700, 6000, 1500.0), ("r7_quiet", -13800, -17000, 3000.0))


def old_foil():
    """The same views with the foil that is on the map now."""
    for c in S["mine"]:
        c.set_visibility(True)


def round_7():
    """Takes the old foil away and sets the trial Blueprints as r7/plan.json has them, in this game only."""
    gone, made, houses = 0, 0, {}
    for a in live(u.Actor):
        name = a.get_class().get_name()
        if name == "BP_VEL_LIV_FoilSnag_C":
            a.destroy_actor()
            gone += 1
        elif name in ("BP_VEL_Slate_A_C", "BP_VEL_Inn_A_C", "BP_VEL_Frame_A_C"):
            houses["VEL_VIL_%s_01" % name[7:-2]] = a
    for i in json.load(open("V:/RR_Velbert/living/r7/plan.json"))["items"]:
        if not i["kind"].startswith(("Foil", "ChimneyCowl", "WindowLamp", "TarpCorner", "PostRag", "Reeds")):
            continue
        cls = u.load_object(None, TRIAL % (i["kind"], i["kind"]))
        if i.get("house_at"):
            p = u.MathLibrary.transform_location(houses[i["on_house"]].get_actor_transform(), u.Vector(*[float(v) for v in i["house_at"]]))
            say("%s at (%.0f, %.0f, %.0f)" % (i["label"], p.x, p.y, p.z))
        else:
            x, y = i["at"][:2]
            hit = u.SystemLibrary.line_trace_single(S["world"], u.Vector(x, y, 2500), u.Vector(x, y, -1500), u.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], u.DrawDebugTrace.NONE, True)
            p = u.Vector(x, y, hit.to_tuple()[4].z if hit else 0.0)
        made += u.MissionMapTestLibrary.map_test_spawn_actor(S["world"], cls, p, u.Rotator(0.0, 0.0, float(i["yaw"]))) is not None
    say("round 7: %d old foil away, %d new things" % (gone, made))


for tail, change in (("_old", old_foil), ("_new", round_7))[1 if os.environ.get("VEL_LOOK") == "r7" else 0:]:
    PLAN += [(0.5, change)]
    for n, x, y, arm in NEW_VIEWS:
        if tail == "_new" or "foil" in n:
            PLAN += [(0.1, lambda x=x, y=y, a=arm: view(x, y, a)), (9.0, lambda n=n, t=tail: shot(n + t)), (1.2, lambda n=n, t=tail: shot(n + t + "2") if t == "_new" else None), (1.2, lambda: None)]
PLAN += [(2.0, lambda: say("DONE")), (0.5, lambda: cmd("quit"))]


def tick(dt):
    if S["world"] is None:
        found = live(u.PlayerCameraManager)
        S["world"] = found[-1] if found else None
    S["wait"] += min(dt, 0.2)
    if S["world"] is None or S["i"] >= len(PLAN) or S["wait"] < PLAN[S["i"]][0]:
        return
    S["wait"], step = 0.0, PLAN[S["i"]][1]
    S["i"] += 1
    try:
        step()
    except Exception as e:  # noqa: BLE001
        say("ERROR step %d: %r" % (S["i"], e))


H = u.register_slate_post_tick_callback(tick)

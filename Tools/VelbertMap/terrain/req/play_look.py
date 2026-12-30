"""Pictures from the running game with units (run_game.sh look <tag>): one medium tank and one squad of each side at the start, ramp 1, ravine 1, a lit and an unlit lie, at the usual (30 m) and the closest zoom;
then every lie lit and unlit at the widest zoom and from 115 m. The fog of war is off, nobody shoots (one owner). Pictures and units.json (where each unit stands in the picture) -> <tag>/play/. Saves nothing."""
import json
import math
import os
import sys
import unreal
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/bridges")
import brg_plan as brg
OUT = "V:/RR_Velbert/terrain/%s/play/" % os.environ.get("VELBERT_TAG", "r3")
os.makedirs(OUT, exist_ok=True)
VEH, SQ = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/", "/Game/RTS_Survival/Blueprints/Squads/"
KIND = {"pz4": VEH + "Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G", "t34": VEH + "Rus_Medium/T34/Rus_Vehicle_T3485_Soviet", "ger": SQ + "Ger/Squad_Ger_Mauser", "rus": SQ + "Rus/Rus_Squad_ArmoredMosin"}
STAND = (("pz4", 150, -520, 200), ("t34", 250, 420, 150), ("ger", -420, -250, 0), ("rus", -380, 480, 0))      # round the middle of the picture, cm north and east
r1 = brg.at("r1", 0.0)
PLACES = {"start": (-21000, -29600), "ramp1": (r1[0], r1[1]), "ravine1": (9000, -4300), "lie_lit": (-400, -10800), "lie_dark": (4200, 11200)}
ARMS = {"usual": 3000.0, "close": 1500.0}
CLOSE = {"mound1": (22400, -12400), "mound2": (22400, 8200), "mound3": (24600, 30800), "metal_field": (-19750, -17800), "rad3": (17100, -17600), "hollow_start": (-25800, -22300)}
CLOSE.update({"top_r%d" % n: tuple(brg.at("r%d" % n, 15.0)[:2]) for n in range(1, 7)})       # where the rock wall ends beside the ramp
_g = json.load(open("V:/RR_Velbert/heath/round3.json"))["growth"]
CLOSE.update({"yard_1": (-6600, -33500), "yard_2": (-6600, -28500), "head_hb1": tuple(brg.at("hb1", -26.0)[:2]), "head_nb1": tuple(brg.at("nb1", -26.0)[:2]), "head_nb2": tuple(brg.at("nb2", 26.0)[:2]), "border_1": (30000, 0), "border_2": (30000, 20000), "post_rails": (-22050, 26900)})
for _a in json.load(open("V:/RR_Velbert/village/placement.json"))["actors"]:
    _k = _a["class"].rsplit("BP_VEL_", 1)[-1][:-2]
    if _k in ("Slate_A", "Slate_B", "Frame_A", "Frame_B", "BurntLorry", "StoveCart", "Kiln", "HeadFrame"):
        CLOSE["head_vil_" + _k] = tuple(_a["at"][:2])
CLOSE.update({"form_camp": (-21000, -29600), "form_strips": (-16800, 11500), "form_west": (-25000, -18000), "form_hollow": (27400, -16000), "form_hill": (6000, -14000), "form_field": (16600, -12600), "form_graves": (-26000, 33000)})
CLOSE.update({"growth_a": tuple(_g[4]), "growth_b": tuple(_g[12])})
CLOSE.update({"form_base": (-13500, 11000), "form_heath": (27000, -6200), "form_crater_near": (-27500, 32700), "border_rim": (13900, -4600), "border_ravine1": (9000, -4300), "border_end_s": (-31500, -5500), "border_end_n": (31500, -5500), "form_milestone_1": (-11620, -33300), "form_milestone_2": (-5150, 25200)})
CLOSE.update({"break_" + n: q for n, q in zip("abcdef", ((-13959, -23468), (-15425, -8573), (-11296, 3940), (-8355, 17056), (20693, 5370), (25141, -14364)))})      # holes in the road
CLOSE.update({"form_canister": (-24300, 35200), "form_grave_east": (-24000, 38800), "edge_strips": (-16800, 11500), "edge_field": (16600, -12600), "scrap_2": (-23000, 26300), "burnt_1": (-24600, -19000)})      # round 7: seen after the save
CLOSE.update({"grave_a": (-25500, 34000), "grave_b": (-23100, 34000), "grave_c": (-26250, 35250), "canister": (-24300, 35200), "form_rails_west": (-25300, -22200), "oak_1": (-13978, -20410), "oak_2": (-16500, -9761), "oak_3": (22800, 3600), "oak_4": (22900, 15561), "oak_5": (-20800, 15200)})
WIDE = {"r7_foil_a": (-23600, -22000, 3000.0, 58.0), "r7_foil_near": (-23700, -22000, 1500.0, 58.0), "r7_wire": (12700, -17300, 1500.0, 58.0), "r7_tarp": (-21500, -15000, 1500.0, 58.0), "all_hills": (-4000, 4000, 40000.0, 50.0), "trestle30": (4100, 4960, 3000.0, 53.0), "trestle15": (4100, 4960, 1500.0, 46.0)}      # x, y, arm, pitch
CLOSE.update({"gun_place": (22560, -17250), "gun_store": (24290, -27300)})      # round 8: brass cases and sandbags
CLOSE.update({"tail_hb1": tuple(brg.at("hb1", 42.0)[:2]), "tail_hb2": tuple(brg.at("hb2", 42.0)[:2])})
CLOSE.update({"group_%d" % k: q for k, q in enumerate(((-14709, -20374), (25850, 36031), (24915, -6165), (-10002, 17891), (18729, 14830), (-1793, 36082), (-13130, -2986), (-14390, -35979), (21590, 25586), (19311, 3724)))})
LIES = {1: (-400, -10800), 2: (4200, 11200), 3: (11000, 32000)}
S = {"t": 0.0, "i": 0, "wait": 0.0, "units": {}, "world": None}
say = lambda text: unreal.log_warning("VELBERT_ " + text)
live = lambda cls: [o for o in unreal.ObjectIterator(cls) if "Default__" not in o.get_path_name() and "PersistentLevel" in o.get_path_name()]
cmd = lambda text: unreal.SystemLibrary.execute_console_command(S["world"], text)


def ground(x, y):
    hit = unreal.SystemLibrary.line_trace_single(S["world"], unreal.Vector(x, y, 1400), unreal.Vector(x, y, -1500), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    t = hit.to_tuple() if hit else None
    return t[4].z if t and t[0] else 0.0


VIEW = {"__name__": "start_view_parts"}                              # the start plate, the player's own view and the fog: the same steps as run_game.sh start
_src = open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/start_view.py", encoding="utf-8").read()
exec(compile(_src[:_src.index("STEPS = [")], "start_view.py", "exec"), VIEW)


def begin():
    for a in live(unreal.Actor):                                     # no mission, no films, no enemy orders while the pictures are taken (in this game only)
        if a.get_class().get_name() in ("BP_VelbertDirector_C", "BP_MissionManager_C"):
            a.destroy_actor()
    cmd("ShowFlag.PostProcessMaterial 0")
    for text in ("DisableAllScreenMessages", "ShowFlag.ScreenMessages 0", "showhud"):
        cmd(text)
    S["cam"] = unreal.MissionMapTestLibrary.map_test_spawn_actor(S["world"], unreal.CameraActor, unreal.Vector(0, 0, 4000), unreal.Rotator())
    S["cam"].camera_component.set_editor_property("constrain_aspect_ratio", False)
    S["cam"].camera_component.set_field_of_view(90.0)
    lies(lambda n: 1 if n == 1 else 0)


def units(place):
    """The four units come just before their pictures and go after them: the two sides open fire on each other."""
    x, y = PLACES[place]
    for kind, dx, dy, yaw in STAND:
        cls = unreal.load_object(None, "%s.%s_C" % (KIND[kind], KIND[kind].rsplit("/", 1)[1]))
        z = ground(x + dx, y + dy)
        a = unreal.MissionMapTestLibrary.map_test_spawn_actor(S["world"], cls, unreal.Vector(x + dx, y + dy, z + 60.0), unreal.Rotator(0.0, 0.0, yaw))
        comp = a.get_component_by_class(unreal.RTSComponent)
        if comp:
            comp.set_editor_property("owning_player", 1)
        S["units"].setdefault(place, []).append((kind, a))


def away(place):
    for _, a in S["units"].pop(place, []):
        try:
            a.destroy_actor()
        except Exception:                                            # it fell in the fight
            pass


def lies(lit):
    """lit(n) = 1: lie n and its dummies burn their lamps, 0: they stand unlit."""
    for a in live(unreal.Actor):
        for tag in a.get_editor_property("tags"):
            part = str(tag).split("_")
            if str(tag).startswith("VEL_Lie_"):
                a.call_method("SetVelbertState", args=(lit(int(part[2])), True))
            elif str(tag).startswith("VEL_Dummy_"):
                a.call_method("SetVelbertState", args=(1 + lit(int(part[2])), True))


def view(x, y, arm, pitch=58.0):
    z = max(ground(x, y), 0.0)
    S["cam"].set_actor_location(unreal.Vector(x - arm * math.cos(math.radians(pitch)), y, z + arm * math.sin(math.radians(pitch))), False, True)
    S["cam"].set_actor_rotation(unreal.Rotator(0.0, -pitch, 0.0), True)
    unreal.GameplayStatics.get_player_controller(S["world"], 0).set_view_target_with_blend(S["cam"], 0.0)


def shot(name, place=None):
    cmd('HighResShot 1600x900 filename="%s%s.png"' % (OUT, name))
    cam, spots = S["cam"], {}
    at, f, r, u = cam.get_actor_location(), cam.get_actor_forward_vector(), cam.get_actor_right_vector(), cam.get_actor_up_vector()

    def pixel(p):
        d = p - at
        depth = max(d.dot(f), 1.0)
        return [round(800 + 800 * d.dot(r) / depth), round(450 - 800 * d.dot(u) / depth)]
    for kind, a in [u for u in S["units"].get(place, []) if unreal.SystemLibrary.is_valid(u[1])]:
        if kind in ("ger", "rus"):
            spots[kind] = [pixel(s.get_actor_location()) for s in live(unreal.SquadUnit) if s.get_actor_location().distance(a.get_actor_location()) < 900.0 and ("rus" in s.get_class().get_name().lower()) == (kind == "rus")]
        else:
            spots[kind] = [pixel(a.get_actor_location() + unreal.Vector(0, 0, 120))]
    S.setdefault("json", {})[name] = spots
    with open(OUT + "units.json", "w") as handle:
        json.dump(S["json"], handle)


def home():
    pawn = unreal.GameplayStatics.get_player_pawn(S["world"], 0)
    at = pawn.get_actor_location()
    say("camera pawn after the tour at (%.0f, %.0f)" % (at.x, at.y))
    player = unreal.GameplayStatics.get_player_controller(S["world"], 0)
    held = player.get_component_by_class(unreal.PlayerCameraController) if player else None
    if held:
        held.set_camera_movement_disabled(True)                      # else the mouse at the window's edge scrolls the camera away between this and the picture
    say("camera movement held: %s" % bool(held))
    pawn.set_actor_location(unreal.Vector(-20200.0, -31200.0, at.z), False, True)


PLACES_DONE = []


def fill(value):
    lights = [c for c in live(unreal.PointLightComponent) if abs(c.get_editor_property("attenuation_radius") - 1350.0) < 1.0]
    for c in lights:
        c.set_intensity(value)
    say("fill lights %d at %.2f" % (len(lights), value))


def plan():
    out = [(20.0, lambda: VIEW["look"](S["world"], "before the start")), (1.0, lambda: VIEW["press_start"](S["world"]))]
    for wait, tail in ((4.0, "_04s"), (36.0, "_40s"), (55.0, "_95s"), (60.0, "_155s")):
        if wait > 50.0:                                              # after the tour: the mouse of an unattended window may lie at its edge and scroll the camera away
            out += [(wait - 0.5, home)]
            wait = 0.5
        out += [(wait, lambda t=tail: VIEW["shot"](S["world"], t))]
    out += [(2.0, home), (0.05, lambda: unreal.SystemLibrary.execute_console_command(S["world"], 'Shot showui filename="%sstart_interface.png"' % OUT)), (3.0, lambda: None)]      # with the player's interface: for village's camp
    out += [(2.0, lambda: VIEW["fog_state"](S["world"])), (1.0, lambda: cmd("ShowFlag.PostProcessMaterial 0")), (3.0, lambda: VIEW["shot"](S["world"], "_155s_no_fog")), (2.0, begin), (25.0, lambda: None)]
    for value in [v for v in os.environ.get("VELBERT_FILL", "").split(",") if v]:            # strengths of the weak lights at the feet of the walls (vel_fill.py), in this game only
        name = "fill_" + value.replace(".", "")
        PLACES[name] = (8250.0, -4200.0)
        out += [(0.0, lambda v=float(value): fill(v))]
        for arm, length in (("usual", 3000.0), ("far", 5200.0)):
            out += [(0.0, lambda a=length: view(8250.0, -4200.0, a)), (5.0, lambda p=name: units(p)), (2.2, lambda p=name, a=arm: shot("%s_%s" % (p, a), p)), (1.2, lambda p=name: away(p))]
        PLACES_DONE.append(name)
    for place, (x, y) in PLACES.items():
        if place in PLACES_DONE:
            continue
        for arm in ARMS:                                             # view first, units a moment before the picture: no time to shoot each other
            out += [(0.0, lambda x=x, y=y, a=ARMS[arm]: view(x, y, a)), (5.0, lambda p=place: units(p)), (2.2, lambda p=place, a=arm: shot("%s_%s" % (p, a), p)), (1.2, lambda p=place: away(p))]
    for name, (x, y) in CLOSE.items():
        out += [(0.0, lambda x=x, y=y, n=name: view(x, y, *((2600.0, 50.0) if n.startswith(("yard", "head")) else (3000.0, 58.0) if n.startswith("growth") else (5200.0, 58.0) if n.startswith(("border", "form")) else (2600.0, 48.0) if n.startswith("top") else (1700.0, 42.0)))), (6.0, lambda n=name: shot(n)), (1.5, lambda: None)]
    for name, (x, y, arm, pitch) in WIDE.items():
        out += [(0.0, lambda x=x, y=y, a=arm, p=pitch: view(x, y, a, p)), (6.0, lambda n=name: shot(n)), (1.5, lambda: None)]
    for on in (1, 0):
        out += [(0.0, lambda on=on: lies(lambda n: on)), (4.0, lambda: None)]
        for n, (x, y) in LIES.items():
            for name, arm in (("widest", 5200.0), ("115m", 11500.0)):
                out += [(0.0, lambda x=x, y=y, a=arm: view(x, y, a)), (6.0, lambda n=n, name=name, on=on: shot("lie%d_%s_%s" % (n, name, "lit" if on else "dark"))), (1.5, lambda: None)]
    return out + [(3.0, lambda: cmd("quit"))]


_only = [k for k in os.environ.get("VELBERT_ONLY", "").split(",") if k]          # a small batch: only the views whose names begin like this
_more = "V:/RR_Velbert/terrain/%s/more.txt" % os.environ.get("VELBERT_TAG", "")          # views asked for while the job still waited in the queue
if _only and os.path.exists(_more):
    _only += [k for k in open(_more).read().replace(",", " ").split() if k not in _only]
if _only:
    PLACES, CLOSE = ({k: v for k, v in d.items() if k.startswith(tuple(_only))} for d in (PLACES, CLOSE))
    LIES = LIES if "lies" in _only else {}
    WIDE = {k: v for k, v in WIDE.items() if k.startswith(tuple(_only))}
PLAN = plan()


def _tick(dt):
    found = live(unreal.PlayerCameraManager) if S["world"] is None else None
    if found:
        S["world"] = found[-1]
    S["wait"] += min(dt, 0.2)
    if S["world"] is None or S["i"] >= len(PLAN) or S["wait"] < PLAN[S["i"]][0]:
        return
    S["wait"], step = 0.0, PLAN[S["i"]][1]
    S["i"] += 1
    try:
        step()
    except Exception as e:
        say("step %d failed: %r" % (S["i"], e))


H = unreal.register_slate_post_tick_callback(_tick)

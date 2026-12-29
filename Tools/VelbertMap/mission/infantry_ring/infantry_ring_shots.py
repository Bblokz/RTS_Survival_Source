"""The steps of infantry_ring_pictures.sh that the mission's script words cannot do. Runs in that game only and saves no asset.
  py infantry_ring_shots.py view <place> <usual|close> | enemy <place> | rings <on|off> | selected | note <picture> | away
Places and camera are those of terrain's unit pictures (terrain/req/play_look.py), so the numbers can be compared with critique_r4.md."""
import json
import math
import os
import sys

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/Velbert/shots/"
ENEMY = "/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_ArmoredMosin.Rus_Squad_ArmoredMosin_C"
TUNING = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/DA_Velbert_Tuning"
PLACES = {"heath": (-5800, -13600), "lie_lit": (-400, -10800), "start": (-21000, -29600), "ramp1": None, "ravine1": (9000, -4300), "lie_dark": (4200, 11200)}
ENEMY_FROM_MIDDLE = (-380, 480)
ARMS = {"usual": 3000.0, "close": 1500.0}
PITCH = 58.0
HALF_WIDTH_PX, HALF_HEIGHT_PX = 800, 450        # 1600x900 with a field of view of 90 degrees
CAMERA_TAG = "InfantryRingCamera"


def say(text):
    unreal.log_warning("VELBERT_RING " + text)


def live(cls):
    return [o for o in unreal.ObjectIterator(cls) if "Default__" not in o.get_path_name() and "PersistentLevel" in o.get_path_name()]


WORLD = live(unreal.PlayerCameraManager)[-1]


def middle(place):
    if place == "ramp1":
        sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/bridges")
        import brg_plan
        return tuple(brg_plan.at("r1", 0.0)[:2])
    return PLACES[place]


def ground(x, y):
    hit = unreal.SystemLibrary.line_trace_single(WORLD, unreal.Vector(x, y, 1400), unreal.Vector(x, y, -1500), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    parts = hit.to_tuple() if hit else None
    return parts[4].z if parts and parts[0] else 0.0


def spawn(cls, at, turn=None):
    return unreal.MissionMapTestLibrary.map_test_spawn_actor(WORLD, cls, at, turn or unreal.Rotator())


def camera():
    old = [a for a in live(unreal.CameraActor) if CAMERA_TAG in [str(t) for t in a.get_editor_property("tags")]]
    if old:
        return old[0]
    made = spawn(unreal.CameraActor, unreal.Vector(0, 0, 4000))
    made.set_editor_property("tags", [CAMERA_TAG])
    made.camera_component.set_editor_property("constrain_aspect_ratio", False)
    made.camera_component.set_field_of_view(90.0)
    return made


def view(place, zoom):
    x, y = middle(place)
    arm, turn, cam = ARMS[zoom], math.radians(PITCH), camera()
    cam.set_actor_location(unreal.Vector(x - arm * math.cos(turn), y, max(ground(x, y), 0.0) + arm * math.sin(turn)), False, True)
    cam.set_actor_rotation(unreal.Rotator(0.0, -PITCH, 0.0), True)
    unreal.GameplayStatics.get_player_controller(WORLD, 0).set_view_target_with_blend(cam, 0.0)


def enemy(place):
    x, y = middle(place)
    x, y = x + ENEMY_FROM_MIDDLE[0], y + ENEMY_FROM_MIDDLE[1]
    squad = spawn(unreal.load_object(None, ENEMY), unreal.Vector(x, y, ground(x, y) + 60.0))
    # One owner for the squad, as in play_look.py: its soldiers stay enemies with their red ring, but the two sides do not open fire at once.
    owner = squad.get_component_by_class(unreal.RTSComponent)
    if owner:
        owner.set_editor_property("owning_player", 1)


def is_enemy(soldier):
    return "rus" in soldier.get_class().get_name().lower()


def rings(word):
    """The switch in the loaded DA_Velbert_Tuning; the asset is not saved."""
    asset = unreal.load_asset(TUNING)
    numbers = asset.get_editor_property("world")
    numbers.set_editor_property("shows_infantry_rings", word == "on")
    asset.set_editor_property("world", numbers)
    say("switch reads %s" % asset.get_editor_property("world").get_editor_property("shows_infantry_rings"))


def selected():
    """Only for comparison: lays the ring of a selected soldier under the own ones. Needs rings off, else the mission takes it away again."""
    for soldier in live(unreal.SquadUnit):
        if is_enemy(soldier):
            continue
        decal, selection = soldier.get_component_by_class(unreal.DecalComponent), soldier.get_component_by_class(unreal.SelectionComponent)
        if decal and selection:
            decal.set_visibility(True)
            decal.set_hidden_in_game(False)
            decal.set_decal_material(selection.get_editor_property("selected_material"))


def note(picture):
    """Where the soldiers stand in the next picture, and which material lies under them."""
    cam, out = camera(), {"ger": [], "rus": []}
    at, forward, right, up = cam.get_actor_location(), cam.get_actor_forward_vector(), cam.get_actor_right_vector(), cam.get_actor_up_vector()
    seen = {}
    for soldier in live(unreal.SquadUnit):
        way = soldier.get_actor_location() - at
        depth = way.dot(forward)
        if depth < 1.0:
            continue
        spot = [round(HALF_WIDTH_PX + HALF_WIDTH_PX * way.dot(right) / depth), round(HALF_HEIGHT_PX - HALF_WIDTH_PX * way.dot(up) / depth), round(HALF_WIDTH_PX / depth, 4)]
        if not (0 <= spot[0] < 2 * HALF_WIDTH_PX and 0 <= spot[1] < 2 * HALF_HEIGHT_PX):
            continue
        side = "rus" if is_enemy(soldier) else "ger"
        out[side].append(spot)
        decal = soldier.get_component_by_class(unreal.DecalComponent)
        name = decal.get_decal_material().get_name() if decal and decal.is_visible() and decal.get_decal_material() else "none"
        seen[(side, name)] = seen.get((side, name), 0) + 1
    say("%s: %s" % (picture, ", ".join("%s %s x%d" % (side, name, count) for (side, name), count in sorted(seen.items()))))
    os.makedirs(OUT, exist_ok=True)
    path = OUT + "infantry_units.json"
    table = json.load(open(path)) if os.path.exists(path) else {}
    table[picture] = out
    with open(path, "w") as handle:
        json.dump(table, handle)


def away():
    for squad in live(unreal.SquadController):
        if "rus_squad_armoredmosin" in squad.get_class().get_name().lower():
            squad.destroy_actor()


try:
    {"view": view, "enemy": enemy, "rings": rings, "selected": selected, "note": note, "away": away}[sys.argv[1]](*sys.argv[2:])
except Exception as problem:
    say("FAILED %s: %r" % (sys.argv[1:], problem))

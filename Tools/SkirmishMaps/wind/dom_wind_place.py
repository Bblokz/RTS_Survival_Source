"""Place the two BP_DOM_WindBreach actors in SK_Domruine (additive; replaces earlier DOM_Wind_* actors only).

Run inside the editor that holds the map (e.g. through dom_cmd.py against dom_editor_server.py). Saves only the map.
South breach: south tower east window bay; north breach mirrors X only, so both blow the same way (east, +Y),
matching the map's fog wind. Never calls step_actors().
"""
import sys

import unreal

TOOLS = "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps"
if TOOLS not in sys.path:
    sys.path.append(TOOLS)
import dom_map_build as D  # noqa: E402

BP = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/Wind/BP_DOM_WindBreach"
MAP = "/Game/RTS_Survival/Maps/Skirmish/SK_Domruine"
SPOTS = {"DOM_Wind_BreachSouth": (-5283.0, -26097.0), "DOM_Wind_BreachNorth": (5283.0, -26097.0)}
YAW = 90.0

sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if not world.get_path_name().startswith(MAP):
    raise RuntimeError("editor world is %s, not SK_Domruine" % world.get_path_name())
D.L()
for actor in sub.get_all_level_actors():
    if actor.get_actor_label().startswith("DOM_Wind_"):
        sub.destroy_actor(actor)
for label, (x, y) in SPOTS.items():
    z = D.gz(x, y)
    # from the asset (Blueprint actor factory): spawn-by-class divides by zero in a -nullrhi editor
    actor = D.spawn_asset(BP, unreal.Vector(x, y, z), unreal.Rotator(0.0, 0.0, YAW))
    actor.set_actor_label(label)
    actor.set_folder_path(D.FOLDER + "Wind")
    print("placed %s at (%.0f, %.0f, %.1f)" % (label, x, y, z))
ok = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
print("saved map %s" % ok)
print("OK" if ok else "SAVE FAILED")

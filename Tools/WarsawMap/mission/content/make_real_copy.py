"""Makes Ger_Warschau_Mission: a throwaway copy of the saved real map with the mission in it, for headless runs before the map agent has taken
the delivery. The real map is only read. Delete the copy when Ger_Warschau itself carries the mission."""
import sys
import traceback

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/mission/content")
import plan                     # noqa: E402
import ue                       # noqa: E402
import wire_map                 # noqa: E402

REAL = "/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau"
COPY = REAL + "/Ger_Warschau_Mission"


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def main():
    unreal.EditorLoadingAndSavingUtils.load_map(REAL)
    if world().get_path_name().split(".")[0] != REAL:
        raise RuntimeError("Ger_Warschau did not open")
    row = plan.read("placement.json")["actors"][0]
    there = [a for a in wire_map.actors(world()) if row["tags"][0] in [str(t) for t in a.tags]]
    if not there:
        kind = ue.EAL.load_blueprint_class(row["class"].rsplit(".", 1)[0])
        director = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(
            kind, unreal.Vector(row["at"][0], row["at"][1], row["dz"]), unreal.Rotator())
        director.set_actor_label(row["label"])
        director.set_editor_property("tags", [unreal.Name(tag) for tag in row["tags"]])
    ue.log("director already there: %s" % bool(there))
    for line in wire_map.wire(world()):
        ue.log("mission " + line)
    if not unreal.EditorLoadingAndSavingUtils.save_map(world(), COPY):
        ue.problem("the copy was not saved")


try:
    main()
except Exception:
    ue.problem(traceback.format_exc())
ue.finish("real copy")

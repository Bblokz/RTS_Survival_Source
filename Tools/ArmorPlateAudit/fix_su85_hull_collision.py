"""2026-12-06 armour QA: SM_SU85_Hull and the SU-85 Soviet hull used the wreck (SM_SU85_Destroyed) as their complex
collision, which has no lower hull, so shells passed through below the casemate. Points them at SM_SU85_Collision,
the collision mesh SM_SU100_Hull (same hull shape, no ghost shells) already uses.

Run headless: UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script="<this> <result.txt>" -nullrhi
"""
import sys

import unreal

MESHES = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/SU85/Meshes/"
COLLISION = MESHES + "SM_SU85_Collision"
HULLS = [MESHES + "SM_SU85_Hull", MESHES + "SM_SU85_Soviet_SpacedArmor_Hull_AddOnPanels"]


def main(argv):
    collision = unreal.load_asset(COLLISION)
    lines = []
    for path in HULLS:
        hull = unreal.load_asset(path)
        before = hull.get_editor_property("complex_collision_mesh")
        hull.set_editor_property("complex_collision_mesh", collision)
        hull.post_edit_change() if hasattr(hull, "post_edit_change") else None
        saved = unreal.EditorAssetLibrary.save_asset(path, False)
        lines.append("%s complex_collision_mesh %s -> %s saved=%s" % (
            path.split("/")[-1], before.get_name() if before else None,
            hull.get_editor_property("complex_collision_mesh").get_name(), saved))
    with open(argv[0], "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")


main(sys.argv[1:])

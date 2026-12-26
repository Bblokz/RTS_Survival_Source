"""River: the quay wall and the small props as instances. warsaw_placement_import.py calls run(world) after the Blueprints of placement.json; never saves.
The copy in Saved/Warsaw/river/ only loads this file."""
import json
import sys

import unreal

T = "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain"
if T not in sys.path:
    sys.path.insert(0, T)
import warsaw_common as pc  # noqa: E402

MESHES = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/River/Meshes/"


def run(world):
    items = json.load(open("D:/UE5Projects/RTS_Survival/Saved/Warsaw/river/instances.json"))
    total = 0
    for name, rows in sorted(items.items()):
        quay = "_Quay_" in name
        mesh = unreal.load_asset(MESHES + name)
        solid = quay and not name.endswith("Breach")
        actor = pc.instance_actor("WAR_RIV_I_" + name[len("SM_WAR_RIV_"):], pc.FOLDER + "Packages/River", mesh,
                                  [pc.transform(x, y, z, yaw, pitch, roll, (sx, sy, sz)) for x, y, z, yaw, pitch, roll, sx, sy, sz in rows], collision=solid)
        comp = actor.get_component_by_class(unreal.HierarchicalInstancedStaticMeshComponent)
        if solid:
            comp.set_collision_profile_name("GroundNoBuilding")
        else:
            comp.set_editor_property("cast_shadow", not name.startswith("SM_WAR_RIV_MudPlates"))
            comp.set_cull_distances(9000, 14000)
        total += comp.get_instance_count()
    return "%d instances of %d meshes" % (total, len(items))

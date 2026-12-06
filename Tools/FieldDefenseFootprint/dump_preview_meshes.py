"""Editor Python: dumps the LOD0 triangles of every field defense preview mesh for footprint_oracle.py.

Run inside the editor (UECP execute_python or the Python console). Writes Saved/FieldDefenseFootprint/dump_<mesh>.txt
and map.json (BXP type -> mesh name). The editor's sandbox only writes inside the project, hence Saved/.
"""
import json
import unreal

SPAWNER_CLASS = "/Game/RTS_Survival/Blueprints/Player/RTS_BP_RTSAsyncSpawner.RTS_BP_RTSAsyncSpawner_C"
# Placed through the HQ's Field Defenses / Economy tabs (UTrainingMenuManager::InitAllGameFieldDefenseTrainingOptions);
# the trench, wire and hedgehog lines place themselves and have no footprint.
FIELD_DEFENSES = [
    "PAK40_PIT", "FLAK37_PIT", "MORTAR_PIT", "PUPPCHEN_PIT", "PANZERSCHRECK_PIT", "TWIN_MG42_PIT", "LE_FH18_PIT",
    "SFH18_PIT", "FLAK88_PIT", "RAIL_PAK_BUNKER", "FLAK88_BUNKER", "FLAKVIERLING_BUNKER", "PZ38T_BUNKER",
    "SUPPLY_CRANE",
]

out_dir = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + "FieldDefenseFootprint/"
spawner = unreal.get_default_object(unreal.load_object(None, SPAWNER_CLASS))
preview_meshes = spawner.get_editor_property("bxp_preview_mesh_map")
type_to_mesh = {}
written = set()
for bxp_type, mesh in preview_meshes.items():
    type_name = str(bxp_type).split(".")[1].split(":")[0]
    if not mesh or not any(type_name == "BTX_GER_" + name for name in FIELD_DEFENSES):
        continue
    type_to_mesh[type_name] = mesh.get_name()
    if mesh.get_name() in written:
        continue
    written.add(mesh.get_name())
    with open(out_dir + "dump_" + mesh.get_name() + ".txt", "w") as dump:
        for section in range(mesh.get_num_sections(0)):
            vertices, triangles = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, section)[:2]
            dump.write("S %d %d\n" % (len(vertices), len(triangles)))
            dump.write(" ".join("%.1f,%.1f,%.1f" % (v.x, v.y, v.z) for v in vertices) + "\n")
            dump.write(" ".join(str(i) for i in triangles) + "\n")
with open(out_dir + "map.json", "w") as map_file:
    json.dump(type_to_mesh, map_file, indent=1)
print("dumped", len(written), "meshes for", len(type_to_mesh), "field defenses to", out_dir)

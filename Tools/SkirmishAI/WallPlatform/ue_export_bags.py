"""Exports the SandBagPack meshes the wall platforms use to FBX (LOD0, no collision) for the Blender build, and lists
their materials and triangle counts. Headless:  run_wp.sh ue_export_bags.py
Out: Saved/SkirmishAI/WallPlatform/bags/<mesh>.fbx + bags.json"""
import json
import os

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/WallPlatform/bags"
os.makedirs(OUT, exist_ok=True)
NAMES = ["SM_SandBag_Single_01", "SM_SandBag_Single_02", "SM_SandBag_Single_03", "SM_SandBag_Wall_01",
         "SM_SandBag_Wall_02", "SM_SandBag_Wall_03"]
info = {}
PATHS = {n: "/Game/SandBagPack/Mesh/" + n for n in NAMES}
PATHS["SM_TankAmmoCrates_A"] = "/Game/MillitaryBase/Meshes/SM_TankAmmoCrates_A"
for name, path in PATHS.items():
    mesh = unreal.load_asset(path)
    sm = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    task = unreal.AssetExportTask()
    task.object = mesh
    task.filename = OUT + "/" + name + ".fbx"
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    opts = unreal.FbxExportOption()
    opts.collision = False
    opts.level_of_detail = False
    opts.vertex_color = False
    task.options = opts
    ok = unreal.Exporter.run_asset_export_task(task)
    b = mesh.get_bounding_box()
    info[name] = {"ok": bool(ok), "tris": sm.get_number_verts(mesh, 0),
                  "mats": [m.material_interface.get_path_name() if m.material_interface else None
                           for m in mesh.static_materials],
                  "min": [b.min.x, b.min.y, b.min.z], "max": [b.max.x, b.max.y, b.max.z],
                  "lods": sm.get_lod_count(mesh)}
json.dump(info, open(OUT + "/bags.json", "w"), indent=1)
unreal.log("WP_BAGS " + json.dumps(info))

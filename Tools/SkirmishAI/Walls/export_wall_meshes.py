"""Exports the Soviet wall and gate meshes to FBX (Saved/SkirmishAI/Walls/fbx) for the layout renders."""
import os
import unreal

OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "SkirmishAI", "Walls", "fbx")
MESHES = ["SM_RustedRefinery_WalkableWall", "SM_RustedRefinery_WalkableWallConnection_Left",
          "SM_RustedRefinery_WalkableWallConnection_Right", "SM_RustedRefinery_WalkableGate"]
registry = unreal.AssetRegistryHelpers.get_asset_registry()
os.makedirs(OUT, exist_ok=True)
for name in MESHES:
    found = [a for a in registry.get_assets_by_class(unreal.TopLevelAssetPath("/Script/Engine", "StaticMesh")) if str(a.asset_name) == name]
    if not found:
        unreal.log_error("RTS_WALL_EXPORT missing " + name)
        continue
    mesh = unreal.load_asset(str(found[0].package_name))
    task = unreal.AssetExportTask()
    task.object = mesh
    task.filename = os.path.join(OUT, name + ".fbx")
    task.automated = True
    task.replace_identical = True
    task.prompt = False
    task.exporter = unreal.StaticMeshExporterFBX()
    ok = unreal.Exporter.run_asset_export_task(task)
    unreal.log("RTS_WALL_EXPORT {} {} {}".format(name, ok, str(found[0].package_name)))

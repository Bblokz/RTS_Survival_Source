"""Headless, read-only: exports the Flak 88 static meshes to OBJ (geometry + UVs) and lists their material slots."""
import os
import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/TeamWeaponCamo/flak88/mesh/"
os.makedirs(OUT, exist_ok=True)
MESHES = {
    "building": "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/Childs/88mmFlak/SM_Flak88_BuildingMesh",
    "preview": "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/Childs/88mmFlak/SM_Flak88_Preview2",
}
lines = []
try:
  for key, path in MESHES.items():
      mesh = unreal.load_asset(path)
      materials = [m.material_interface.get_path_name() if m.material_interface else None
                   for m in mesh.static_materials]
      for extension in ("obj", "fbx"):
          task = unreal.AssetExportTask()
          task.object = mesh
          task.filename = OUT + key + "." + extension
          task.automated = True
          task.prompt = False
          task.replace_identical = True
          if extension == "fbx":
              task.options = unreal.FbxExportOption()
          ok = unreal.Exporter.run_asset_export_task(task)
          lines.append(f"{key} {extension} ok={ok}")
      lines.append(f"{key} materials={materials}")
finally:
  for line in lines:
      unreal.log("TWCAMO " + line)
  unreal.SystemLibrary.quit_editor()

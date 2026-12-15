"""Exports the turret meshes that carry a lamp beam (Sperber night sight kit on the Panthers, the Sd.Kfz. 7 searchlight)
to FBX, so build_lamp_beams.py can place the lamp on the cupola and measure the searchlight lens.
Run headless (copy this file first: a script run from its Source path does not execute):
  UnrealEditor-Cmd <uproject> -nullrhi -unattended "-ExecCmds=py <copy>"
Writes Saved/ClaudeExports/LampBeams/source/<mesh>.fbx.
"""
import os

import unreal

OUT_DIR = "D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/LampBeams/source"
TURRETS = "/Game/RTS_Survival/Blueprints/Turrets/German/Heavy/"
VEHICLES = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
MESHES = [
    TURRETS + "PantherTurrets/PantherD/Meshes/SK_PantherD_Turret",
    TURRETS + "PantherTurrets/PantherG/Meshes/SM_PantherG_Turret",
    VEHICLES + "Ger_Heavy/PantherII/StrikeDivision/SK_PantherII_Turret_SD",
    VEHICLES + "Ger_ArmoredCar/Sdkfz7_Flak/Turret/SK_Sdkfz7Flak_SearchlightTurret",
]


def export_mesh(path):
    mesh = unreal.load_asset(path)
    task = unreal.AssetExportTask()
    task.object = mesh
    task.filename = "%s/%s.fbx" % (OUT_DIR, mesh.get_name())
    task.automated = True
    task.replace_identical = True
    task.prompt = False
    task.exporter = unreal.SkeletalMeshExporterFBX()
    options = unreal.FbxExportOption()
    options.set_editor_property("ascii", False)
    options.set_editor_property("export_morph_targets", False)
    task.options = options
    ok = unreal.Exporter.run_asset_export_task(task)
    materials = [str(m.material_slot_name) + "=" + (m.material_interface.get_name() if m.material_interface else "-")
                 for m in mesh.get_editor_property("materials")]
    unreal.log("LAMP_EXPORT %s ok=%s materials=%s" % (mesh.get_name(), ok, materials))


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    for path in MESHES:
        try:
            export_mesh(path)
        except Exception as error:  # noqa: BLE001
            unreal.log_error("LAMP_EXPORT FAILED %s %s" % (path, error))


main()

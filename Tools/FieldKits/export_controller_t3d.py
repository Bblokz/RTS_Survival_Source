"""Read-only: exports RTS_BP_PlayerController to T3D (Saved/FieldKits/ControllerT3D/) to inspect GetPlayerTechs."""
import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/FieldKits/ControllerT3D/RTS_BP_PlayerController.t3d"
asset = unreal.load_asset("/Game/RTS_Survival/Blueprints/Player/RTS_BP_PlayerController")
task = unreal.AssetExportTask()
task.object = asset
task.filename = OUT
task.exporter = unreal.ObjectExporterT3D()
task.automated = True
task.prompt = False
task.replace_identical = True
unreal.log("CONTROLLER_T3D %s" % unreal.Exporter.run_asset_export_task(task))

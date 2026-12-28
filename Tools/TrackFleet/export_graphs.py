"""Text of the graphs of every tracked vehicle Blueprint and its parents, to Saved/TrackFleet/graphs (run_py.sh)."""
import json
import unreal
R = "D:/UE5Projects/RTS_Survival/Saved/TrackFleet/"
todo = set(json.load(open(R + "inventory.json"))["vehicles"])
todo |= {"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/RTS_BP_TrackedTankMaster", "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/RTS_BP_TrackedTank_Embedded"}
done = 0
for path in sorted(todo):
    asset = unreal.load_asset(path)
    if not isinstance(asset, unreal.Blueprint):
        continue
    task = unreal.AssetExportTask()
    task.object, task.filename = asset, R + "graphs/%s.txt" % path.split("/")[-1]
    task.automated, task.prompt, task.replace_identical = True, False, True
    task.exporter = unreal.ObjectExporterT3D()
    done += unreal.Exporter.run_asset_export_task(task)
print("ZZ exported", done, "of", len(todo))

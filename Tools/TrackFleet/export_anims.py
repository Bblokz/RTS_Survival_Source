"""Text of the graphs of every animation Blueprint on a converted chassis mesh, to Saved/TrackFleet/anims (run_py.sh)."""
import glob, json, os
import unreal
R = "D:/UE5Projects/RTS_Survival/Saved/TrackFleet/"
os.makedirs(R + "anims", exist_ok=True)
found = {}
chassis = {m for g in glob.glob("D:/UE5Projects/RTS_Survival/Source/Tools/TrackFleet/gears/*/gear.json") for m in json.load(open(g))["meshes"]}
for name, v in json.load(open(R + "inventory.json"))["vehicles"].items():
    for c in v["components"]:
        if c.get("anim") and c.get("mesh") in chassis and "/Game/" in c["anim"]:
            found.setdefault((c["anim"], c["mesh"]), []).append(name.split("/")[-1])
for (anim, mesh), users in sorted(found.items()):
    asset = unreal.load_asset(anim.split(".")[0])
    out = R + "anims/%s.txt" % anim.split("/")[-1].split(".")[0]
    if isinstance(asset, unreal.AnimBlueprint):
        task = unreal.AssetExportTask()
        task.object, task.filename, task.automated, task.prompt, task.exporter = asset, out, True, False, unreal.ObjectExporterT3D()
        unreal.Exporter.run_asset_export_task(task)
    print("ZZ", anim.split("/")[-1].split(".")[0], (mesh or "").split("/")[-1], len(users))

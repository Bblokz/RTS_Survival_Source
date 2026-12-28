"""Before the first build: copies the asset files of every tracked chassis to Saved/TrackFleet/backup and makes untouched copies of
meshes and physics assets under _TrackFleetOld (the builder reads the old wheels and collision from those). Never overwrites a copy."""
import glob
import json
import os
import shutil
import sys
import unreal

ROOT = "D:/UE5Projects/RTS_Survival/"
sys.path.insert(0, ROOT + "Source/Tools/TrackFleet")
EAL, OLD = unreal.EditorAssetLibrary, "/Game/RTS_Survival/_TrackFleetOld/"
for file in sorted(glob.glob(ROOT + "Source/Tools/TrackFleet/gears/*/gear.json")):
    for path in json.load(open(file))["meshes"]:
        mesh, name = unreal.load_asset(path), path.split("/")[-1]
        physics = mesh.get_editor_property("physics_asset")
        for asset in (mesh, physics, mesh.get_editor_property("skeleton")):
            package = asset.get_path_name().split(".")[0]
            source = ROOT + "Content" + package[len("/Game"):] + ".uasset"
            target = ROOT + "Saved/TrackFleet/backup" + package[len("/Game"):] + ".uasset"
            if not os.path.exists(target):
                os.makedirs(os.path.dirname(target), exist_ok=True)
                shutil.copy2(source, target)
        if not EAL.does_asset_exist(OLD + name):
            old = EAL.duplicate_asset(path, OLD + name)
            old_physics = EAL.duplicate_asset(physics.get_path_name().split(".")[0], OLD + "Phy_" + name)
            old.set_editor_property("physics_asset", old_physics)
            EAL.save_loaded_asset(old_physics)
            EAL.save_loaded_asset(old)
        print("ZZ", name, "physics", physics.get_name(), "sockets", mesh.num_sockets())
print("ZZ done")

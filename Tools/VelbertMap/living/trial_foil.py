"""run_cmdlet.sh trial_foil.py trial_foil render   The darker, crumpled radar foil (living/r7/) as its own mesh, textures and material instances in Velbert/Living_Work. The foil in use stays as it is.
Into the game (install window): without VEL_LIV_OUT run textures.py, generate.py -- FoilSnag (Blender) and pose.py FoilSnag, then VEL_ONLY=textures,meshes VEL_KINDS=FoilSnag bash run_cmdlet.sh build.py build_foil render"""
import json
import os
import sys
import traceback

os.environ["VEL_KINDS"] = "FoilSnag"
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/living")
import build as b       # noqa: E402

try:
    if b.owner_status() == "AWAY":
        live = b.MATERIALS
        b.DROP = "V:/RR_Velbert/living/r7/"
        b.MESHES, b.MATERIALS = b.TRIAL + "/Meshes", b.TRIAL + "/Materials"
        for folder in (b.MESHES, b.MATERIALS):
            b.ASSETS.make_directory(folder)
        b.build_textures()
        for slot in json.load(open(b.DROP + "fbx/info.json"))["FoilSnag"]["slots"]:
            path = b.MATERIALS + "/MI_" + slot
            mi = b.unreal.load_asset(path) if b.ASSETS.does_asset_exist(path) else b.ASSETS.duplicate_asset(live + "/MI_" + slot, path)
            for key in ("BC", "N", "ORM"):
                b.MEL.set_material_instance_texture_parameter_value(mi, key, b.need(b.MATERIALS + "/T_VEL_LIV_Atlas_" + key))
            b.MEL.update_material_instance(mi)
            b.save(path)
            b.log("instance", slot, b.MEL.get_material_instance_texture_parameter_value(mi, "BC").get_path_name())
        b.build_meshes()
        b.log("mesh", json.dumps(b.REPORT.get("meshes")))
except Exception:  # noqa: BLE001
    b.error("trial", traceback.format_exc())
b.log("TRIAL FOIL DONE errors:", len(b.REPORT["errors"]))

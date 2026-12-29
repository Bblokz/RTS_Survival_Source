"""run_cmdlet.sh trial_r7.py trial_r7 render   What is new in round 7 (three foil shapes, chimney cowl, window lamp, house smoke), whole Blueprints in Velbert/Living_Work, from living/r7/. The things in use stay as they are.
Pictures and tests take them with VEL_LIV_TRIAL=1 (vel_living_place.py)."""
import json
import os
import sys
import traceback

NEW = ("FoilSnag", "FoilFlat", "FoilWire", "ChimneyCowl", "WindowLamp", "TarpCorner", "PostRag", "Reeds")
os.environ.update(VEL_KINDS=",".join(NEW), VEL_FX="HouseSmoke")
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/living")
import build as b       # noqa: E402

try:
    if b.owner_status() == "AWAY":
        live, b.DROP, b.HOME = b.MATERIALS, "V:/RR_Velbert/living/r7/", b.TRIAL
        b.MESHES, b.FX = b.TRIAL + "/Meshes", b.TRIAL + "/Fx"
        for folder in (b.MESHES, b.FX, b.TRIAL + "/Materials"):
            b.ASSETS.make_directory(folder)
        b.build_fx()                                    # uses the Puff material in use, only read
        b.MATERIALS = b.TRIAL + "/Materials"
        b.build_textures()
        info = json.load(open(b.DROP + "fbx/info.json"))
        for slot in sorted({s for n in NEW for s in info[n]["slots"]}):
            path = b.MATERIALS + "/MI_" + slot
            mi = b.unreal.load_asset(path) if b.ASSETS.does_asset_exist(path) else b.ASSETS.duplicate_asset(live + "/MI_" + slot, path)
            for key in ("BC", "N", "ORM"):
                b.MEL.set_material_instance_texture_parameter_value(mi, key, b.need(b.MATERIALS + "/T_VEL_LIV_Atlas_" + key))
            b.MEL.update_material_instance(mi)
            b.save(path)
            b.log("instance", slot, b.MEL.get_material_instance_texture_parameter_value(mi, "BC").get_path_name())
        b.build_meshes()
        b.build_props()
        b.log("mesh", json.dumps(b.REPORT.get("meshes")))
except Exception:  # noqa: BLE001
    b.error("trial", traceback.format_exc())
b.log("TRIAL R7 DONE errors:", len(b.REPORT["errors"]))

"""Put cobble version A on the live Berlin roads.
New: M_BerlinRoadCobble + 6 textures. Changed: MI_BerlinRoad_D_A / M_A / S_A only (new parent + cobble values).
M_BerlinRoad itself stays as it is, because Paris and Warsaw use it."""
import json, sys, traceback
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Saved/CobbleDepth")
import unreal as ue
import r3_material as r3
from cobble_material import EDIT, ROAD_DIR, need
from cobble_settings import GUTTERS, TIERS
from pack_paths import PACKED

LIB = ue.EditorAssetLibrary
NEW = "M_BerlinRoadCobble"


def main():
    gains = json.loads((PACKED / "calibration.json").read_text(encoding="utf-8"))
    if LIB.does_asset_exist(f"{ROAD_DIR}/{NEW}"):
        raise RuntimeError(NEW + " already exists, nothing done")
    tiles = r3.import_packed(ROAD_DIR + "/Textures")
    # never_stream stays True (set by import_packed): the streamer cannot see the tiling inside the custom node.
    master = r3.build("A", tiles, ROAD_DIR, NEW)
    stats = EDIT.get_statistics(master)
    print("PBR master", stats.num_pixel_shader_instructions)
    new = [t for f in tiles.values() for t in f.values()] + [master]
    live = []
    for tier, (width, _, family) in TIERS.items():
        mi = need(ue.load_asset(f"{ROAD_DIR}/MI_BerlinRoad_{tier}"), tier)
        before = {k: EDIT.get_material_instance_texture_parameter_value(mi, k).get_path_name()
                  for k in r3.TEXTURE_PARAMETERS}
        scalars = {k: EDIT.get_material_instance_scalar_parameter_value(mi, k) for k in r3.ROAD_SCALARS}
        EDIT.set_material_instance_parent(mi, master)
        for key, tex in tiles[family].items():
            EDIT.set_material_instance_texture_parameter_value(mi, r3.DETAILS[key][0], tex)
        EDIT.set_material_instance_vector_parameter_value(mi, "CobbleLayout", ue.LinearColor(width, *GUTTERS[tier], 1.0))
        EDIT.set_material_instance_vector_parameter_value(
            mi, "CobbleGain", ue.LinearColor(*gains[tier]["gain_linear_rgb"], 1.0))
        for switch, on in (("CobbleHasRails", tier == "M_A"), ("CobbleHasCover", tier == "D_A"), ("CobbleOn", True)):
            if on:
                EDIT.set_material_instance_static_switch_parameter_value(mi, switch, True)
        EDIT.update_material_instance(mi)
        assert EDIT.get_material_instance_static_switch_parameter_value(mi, "CobbleOn")
        assert before == {k: EDIT.get_material_instance_texture_parameter_value(mi, k).get_path_name() for k in before}
        assert scalars == {k: EDIT.get_material_instance_scalar_parameter_value(mi, k) for k in scalars}
        live.append(mi)
        count = EDIT.get_statistics(mi).num_pixel_shader_instructions
        print("PBR", tier, "instructions", count)
        if not 380 <= count <= 460:
            raise RuntimeError(f"{tier}: {count} instructions, expected about 431 (0 = not compiled); nothing saved")
    for asset in new + live:
        if not LIB.save_loaded_asset(asset, False):
            raise RuntimeError("NOT SAVED " + asset.get_name())
        print("PBR saved", asset.get_path_name())
    print("PBR COBBLE INSTALLED")


try:
    main()
except Exception:
    print("PBR FAILED\n" + traceback.format_exc())

"""SK_Greenhouse round 3b: the start halls' trade traces as Unreal decal materials.

Run inside an editor (any map): import gh_trade_decal_build as TD; print(TD.run()); print(TD.verify())
Imports the atlas drawn by gh_trade_decals.py (Saved/SkirmishMaps/Greenhouse/decals) and makes one material instance
per cell, children of the Berlin rubble decal master, exactly as gh_decal_build.py does for the glass atlas. The
master is not touched.

    /Game/RTS_Survival/Blueprints/Environment/Greenhouse/Decals/
        T_GH_TradeDecal_BCO, T_GH_TradeDecal_NRS, MI_GH_TradeDecal_<NN>_<Name>
"""
import unreal

import gh_decal_build as GD

FOLDER, MASTER = GD.FOLDER, GD.MASTER
NAMES = ["PotRows", "PotsFallen", "SoilHeap", "BarrowTrail", "ShardField", "SackRows", "PalletRows", "StrawSpill", "FernBeds", "BedRows", "BedHex", "BedBorder", "BedHexPlain"]
# soil and fired clay: no gloss, the bed (soil, straw) as opaque as drawn
SCALARS = {"NormalStrength": 0.8, "RoughnessMul": 1.0, "BedOpacity": 1.0, "Opacity": 1.0}
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
ATL = unreal.AssetToolsHelpers.get_asset_tools()


def run():
    out = [GD.import_texture("T_GH_TradeDecal_BCO", True, unreal.TextureCompressionSettings.TC_DEFAULT),
           GD.import_texture("T_GH_TradeDecal_NRS", False, unreal.TextureCompressionSettings.TC_MASKS)]
    master = unreal.load_asset(MASTER)
    if master is None:
        raise RuntimeError("missing " + MASTER)
    bco, nrs = unreal.load_asset(FOLDER + "/T_GH_TradeDecal_BCO"), unreal.load_asset(FOLDER + "/T_GH_TradeDecal_NRS")
    for i, nm in enumerate(NAMES):
        name = "MI_GH_TradeDecal_%02d_%s" % (i, nm)
        path = FOLDER + "/" + name
        mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else ATL.create_asset(
            name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, master)
        MEL.set_material_instance_texture_parameter_value(mi, "RubbleBCO", bco)
        MEL.set_material_instance_texture_parameter_value(mi, "RubbleNRS", nrs)
        MEL.set_material_instance_scalar_parameter_value(mi, "Cell", float(i))
        for key, value in SCALARS.items():
            MEL.set_material_instance_scalar_parameter_value(mi, key, value)
        MEL.update_material_instance(mi)
        out.append("%s cell %d saved=%s" % (name, i, EAL.save_asset(path, only_if_is_dirty=False)))
    return "\n".join(out)


def verify():
    bad = []
    for i, nm in enumerate(NAMES):
        path = FOLDER + "/MI_GH_TradeDecal_%02d_%s" % (i, nm)
        mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else None
        if mi is None:
            bad.append("missing " + path)
            continue
        if mi.get_editor_property("parent") is None or mi.get_editor_property("parent").get_path_name().split(".")[0] != MASTER:
            bad.append("parent " + path)
        if abs(MEL.get_material_instance_scalar_parameter_value(mi, "Cell") - i) > 1e-3:
            bad.append("cell " + path)
        for key, tex in (("RubbleBCO", "T_GH_TradeDecal_BCO"), ("RubbleNRS", "T_GH_TradeDecal_NRS")):
            t = MEL.get_material_instance_texture_parameter_value(mi, key)
            if t is None or t.get_name() != tex:
                bad.append("%s %s" % (key, path))
    return "PROBLEMS %s" % (bad or "none")

"""SK_Greenhouse round 2d: the broken-glass ground decals as Unreal assets.

Run inside an editor (any map): import gh_decal_build as GD; GD.run()
Imports the atlas drawn by gh_glass_decals.py (Saved/SkirmishMaps/Greenhouse/decals) and makes one material
instance per cell, children of the Berlin rubble decal master (M_BerlinRubbleDecal: atlas cell picker, per-decal
brightness / mirror / opacity through the decal colour, slope fade). The master is not touched.

    /Game/RTS_Survival/Blueprints/Environment/Greenhouse/Decals/
        T_GH_GlassDecal_BCO, T_GH_GlassDecal_NRS, MI_GH_GlassDecal_<NN>_<Name>

Placed decal: rotation pitch -90, DecalSize (depth, size / 2, size / 2); size 400 cm draws the atlas at true scale
(the 2.5 m roof pane 2.5 m wide). gh_map_build.step_decals places them from GH_dress.json.
"""
import unreal

FOLDER = "/Game/RTS_Survival/Blueprints/Environment/Greenhouse/Decals"
MASTER = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RubbleDecals/M_BerlinRubbleDecal"
SRC = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/decals"
NAMES = ["HexPaneShatter", "HexPaneBroken", "HoneycombPrint", "HexShardField", "CrumbFan", "GlassDust", "TwinHex",
         "SmallTiles"]
# glass: sharper facets than rubble, and the dust bed a little thinner than drawn
SCALARS = {"NormalStrength": 1.0, "RoughnessMul": 1.0, "BedOpacity": 0.9, "Opacity": 1.0}
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
ATL = unreal.AssetToolsHelpers.get_asset_tools()


def import_texture(name, srgb, compression):
    task = unreal.AssetImportTask()
    task.filename = SRC + "/" + name + ".png"
    task.destination_path = FOLDER
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    ATL.import_asset_tasks([task])
    tex = unreal.load_asset(FOLDER + "/" + name)
    if tex is None:
        raise RuntimeError("import failed " + name)
    tex.set_editor_property("srgb", srgb)
    tex.set_editor_property("compression_settings", compression)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("virtual_texture_streaming", False)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    ok = EAL.save_asset(FOLDER + "/" + name, only_if_is_dirty=False)
    return "%s %dx%d saved=%s" % (name, tex.blueprint_get_size_x(), tex.blueprint_get_size_y(), ok)


def run():
    out = [import_texture("T_GH_GlassDecal_BCO", True, unreal.TextureCompressionSettings.TC_DEFAULT),
           import_texture("T_GH_GlassDecal_NRS", False, unreal.TextureCompressionSettings.TC_MASKS)]
    master = unreal.load_asset(MASTER)
    if master is None:
        raise RuntimeError("missing " + MASTER)
    bco, nrs = unreal.load_asset(FOLDER + "/T_GH_GlassDecal_BCO"), unreal.load_asset(FOLDER + "/T_GH_GlassDecal_NRS")
    for i, nm in enumerate(NAMES):
        name = "MI_GH_GlassDecal_%02d_%s" % (i, nm)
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
    """Read-only: every instance has the master, both atlas textures and its own cell."""
    bad, n = [], 0
    for i, nm in enumerate(NAMES):
        path = FOLDER + "/MI_GH_GlassDecal_%02d_%s" % (i, nm)
        mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else None
        if mi is None:
            bad.append(path + ": missing")
            continue
        n += 1
        if mi.get_editor_property("parent").get_path_name().split(".")[0] != MASTER:
            bad.append(nm + ": parent")
        if abs(MEL.get_material_instance_scalar_parameter_value(mi, "Cell") - i) > 1e-3:
            bad.append(nm + ": cell")
        for key, want in (("RubbleBCO", "T_GH_GlassDecal_BCO"), ("RubbleNRS", "T_GH_GlassDecal_NRS")):
            tex = MEL.get_material_instance_texture_parameter_value(mi, key)
            if tex is None or tex.get_name() != want:
                bad.append("%s: %s is %s" % (nm, key, tex.get_name() if tex else None))
    return "%d decal instances checked; PROBLEMS: %s" % (n, bad or "none")

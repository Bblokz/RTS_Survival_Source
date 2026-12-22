"""Makes M_WB_Guide, the unlit material of the builder's brush rings and frames. Colour comes from the per-instance
custom data of the instanced line mesh (AWorldBuilderObjectStage). Run in the throwaway editor (wb_cmd.py)."""
import unreal

FOLDER = "/Game/RTS_Survival/WorldBuilder/Materials"
NAME = "M_WB_Guide"


def build():
    path = "%s/%s" % (FOLDER, NAME)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        material = unreal.load_asset(path)
        unreal.MaterialEditingLibrary.delete_all_material_expressions(material)
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, FOLDER, unreal.Material,
                                                                           unreal.MaterialFactoryNew())
    library = unreal.MaterialEditingLibrary
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("disable_depth_test", True)
    material.set_editor_property("used_with_instanced_static_meshes", True)
    color = library.create_material_expression(material, unreal.MaterialExpressionPerInstanceCustomData3Vector, -500, 0)
    glow = library.create_material_expression(material, unreal.MaterialExpressionMultiply, -250, 0)
    glow.set_editor_property("const_b", 2.0)
    library.connect_material_expressions(color, "", glow, "A")
    library.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    opacity = library.create_material_expression(material, unreal.MaterialExpressionConstant, -250, 200)
    opacity.set_editor_property("r", 0.85)
    library.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    library.recompile_material(material)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(material, False)
    print("%s saved %s" % (path, saved))
    return saved

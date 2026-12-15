import unreal
folder="/Game/RTS_Survival/SpecialEffects/Airburst"
name="M_AirburstSpark"
if not unreal.EditorAssetLibrary.does_asset_exist(folder+"/"+name):
    mat=unreal.AssetToolsHelpers.get_asset_tools().create_asset(name,folder,unreal.Material,unreal.MaterialFactoryNew())
    mat.set_editor_property("shading_model",unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("used_with_instanced_static_meshes",True)
    lib=unreal.MaterialEditingLibrary
    rgb=lib.create_material_expression(mat,unreal.MaterialExpressionVectorParameter,-350,0)
    rgb.set_editor_property("parameter_name","AirburstStreakColor")
    rgb.set_editor_property("default_value",unreal.LinearColor(32,9,1.3,1))
    assert lib.connect_material_property(rgb,"",unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.recompile_material(mat)
    assert unreal.EditorAssetLibrary.save_loaded_asset(mat,False)
unreal.log("AIRBURST_MATERIAL PASS")

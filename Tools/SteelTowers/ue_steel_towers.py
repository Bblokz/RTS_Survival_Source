# Gives M_SteelTowersAtlas a metallic mask packed with its roughness (bake_rough_metal.py).
#   1. export()  writes the atlas diffuse and roughness TGAs to Saved/SteelTowers/
#   2. python bake_rough_metal.py <Saved>/SteelTowers
#   3. apply()   imports T_SteelTowersAtlas_RoughMetal and wires the master (safe to run again)
# Master: Roughness = RoughMetal.R, Metallic = RoughMetal.G * Metallic (1),
# BaseColor = BaseColor * lerp(1, MetalBaseBoost, metallic) so bare steel does not render black.
import unreal

SRC = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + "SteelTowers/"
ROOT = "/Game/RTS_Survival/Meshes/Industrial/DestroyedSteelTowers"
MAT = ROOT + "/Materials/M_SteelTowersAtlas"
TEX = ROOT + "/Textures"
NEW = "T_SteelTowersAtlas_RoughMetal"
mel = unreal.MaterialEditingLibrary
P = unreal.MaterialProperty


def save(asset):
    return unreal.EditorLoadingAndSavingUtils.save_packages([asset.get_outermost()], False)


def export(out=SRC):
    for suffix in ("Diffuse", "Roughness"):
        task = unreal.AssetExportTask()
        task.object = unreal.load_asset(TEX + "/T_SteelTowersAtlas_" + suffix)
        task.filename = out + "T_Steel_%s.tga" % suffix
        task.automated = True
        task.prompt = False
        task.replace_identical = True
        unreal.Exporter.run_asset_export_task(task)


def apply(src=SRC):
    task = unreal.AssetImportTask()
    task.filename = src + NEW + ".png"
    task.destination_path = TEX
    task.destination_name = NEW
    task.automated = True
    task.replace_existing = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.load_asset(TEX + "/" + NEW)
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    unreal.log_warning("PBR towers tex saved=%s" % save(tex))

    mat = unreal.load_asset(MAT)
    node = lambda n: unreal.find_object(None, mat.get_path_name() + ":" + n)
    base = node("MaterialExpressionTextureSampleParameter2D_0")
    rough = node("MaterialExpressionTextureSampleParameter2D_2")
    metal = node("MaterialExpressionScalarParameter_0")
    assert str(rough.get_editor_property("parameter_name")) == "Roughness"
    assert str(metal.get_editor_property("parameter_name")) == "Metallic"
    rough.set_editor_property("texture", tex)
    rough.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    if mel.get_material_property_input_node(mat, P.MP_METALLIC) == metal:
        metal.set_editor_property("default_value", 1.0)
        mask = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -300, 250)
        assert mel.connect_material_expressions(rough, "G", mask, "A")
        assert mel.connect_material_expressions(metal, "", mask, "B")
        assert mel.connect_material_property(mask, "", P.MP_METALLIC)
        boost = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -600, -450)
        boost.set_editor_property("parameter_name", "MetalBaseBoost")
        boost.set_editor_property("default_value", 2.1)
        lerp = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -300, -400)
        lerp.set_editor_property("const_a", 1.0)
        assert mel.connect_material_expressions(boost, "", lerp, "B")
        assert mel.connect_material_expressions(mask, "", lerp, "Alpha")
        mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -150, -250)
        assert mel.connect_material_expressions(base, "RGB", mul, "A")
        assert mel.connect_material_expressions(lerp, "", mul, "B")
        assert mel.connect_material_property(mul, "", P.MP_BASE_COLOR)
    mel.recompile_material(mat)
    unreal.log_warning("PBR towers master saved=%s" % save(mat))

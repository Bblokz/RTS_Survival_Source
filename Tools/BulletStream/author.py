"""Run via UnrealEditor-Cmd -run=pythonscript after synthesize.py."""
import unreal as ue
from pathlib import Path

root = "/Game/RTS_Survival/SpecialEffects/BulletStream"
assets = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
edit = ue.MaterialEditingLibrary
source = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_saved_dir())) / "BulletStream"
task = ue.AssetImportTask()
task.set_editor_property("filename", str(source / "SW_BulletStream_Loop.wav"))
task.set_editor_property("destination_path", root)
task.set_editor_property("automated", True)
task.set_editor_property("replace_existing", True)
task.set_editor_property("save", False)
tools.import_asset_tasks([task])
sound = assets.load_asset(root + "/SW_BulletStream_Loop")
sound.set_editor_property("looping", True)
assert assets.save_loaded_asset(sound, False)

name = "M_BulletStream"
material = (assets.load_asset(root + "/" + name) if assets.does_asset_exist(root + "/" + name)
            else tools.create_asset(name, root, ue.Material, ue.MaterialFactoryNew()))
edit.delete_all_material_expressions(material)
material.set_editor_property("blend_mode", ue.BlendMode.BLEND_ADDITIVE)
material.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
material.set_editor_property("two_sided", True)
color = edit.create_material_expression(material, ue.MaterialExpressionVertexColor, -500, 0)
gain = edit.create_material_expression(material, ue.MaterialExpressionMultiply, -230, 0)
gain.set_editor_property("const_b", 8.0)
assert edit.connect_material_expressions(color, "", gain, "A")
assert edit.connect_material_property(gain, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)
assert edit.connect_material_property(color, "A", ue.MaterialProperty.MP_OPACITY)
edit.recompile_material(material)
assert assets.save_loaded_asset(material, False)
ue.log("BULLET_STREAM_SAVED " + str(sound.get_editor_property("looping")) + " " + str(material))

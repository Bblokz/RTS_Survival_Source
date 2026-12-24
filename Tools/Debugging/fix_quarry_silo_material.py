"""The merged quarry silo uses the engine's FlattenMaterial, which has no instanced-mesh flag, so a cooked game draws it grey.
Gives it a project copy of that parent with the flag. Run headless with -run=pythonscript."""
import unreal

LIB, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
COPY = '/Game/AtlassedQuarry/M_FlattenMaterial_Instanced'
silo = unreal.load_asset('/Game/AtlassedQuarry/SM_Quarry_Silo3.M_SM_Quarry_Silo3')
if not silo:
    raise RuntimeError('silo material not found')
textures = {str(n): MEL.get_material_instance_texture_parameter_value(silo, n) for n in MEL.get_texture_parameter_names(silo)}
parent = unreal.load_asset(COPY) if LIB.does_asset_exist(COPY) else LIB.duplicate_asset('/Engine/EngineMaterials/FlattenMaterial', COPY)
parent.set_editor_property('used_with_instanced_static_meshes', True)
MEL.recompile_material(parent)
ok_parent = LIB.save_loaded_asset(parent, False)
silo.modify()
MEL.set_material_instance_parent(silo, parent)
MEL.update_material_instance(silo)
after = {str(n): MEL.get_material_instance_texture_parameter_value(silo, n) for n in MEL.get_texture_parameter_names(silo)}
same = textures == after
ok_silo = same and unreal.EditorLoadingAndSavingUtils.save_packages([silo.get_outermost()], False)
unreal.log_warning(f'SILO class={silo.get_class().get_name()} textures={len(textures)} same={same} parent_saved={ok_parent} silo_saved={ok_silo} base={silo.get_base_material().get_path_name()}')

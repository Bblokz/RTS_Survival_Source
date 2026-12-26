"""Commandlet step: MI_Paris_Ballast, the dark gravel under the rails of the Soviet yard: a child of the bought gravel with a darkened copy of its own picture.
(A child of the shield rail's gravel lay like a grey sheet over the sleepers.)"""
import unreal

DIR = "/Game/RTS_Survival/Blueprints/Environment/Paris/Terrain"
lib, eal = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
tex = unreal.load_asset(DIR + "/T_Paris_Ballast") or eal.duplicate_asset("/Game/LowPolyForest/Textures/T_Gravel_01", DIR + "/T_Paris_Ballast")
tex.set_editor_property("adjust_brightness", 0.42)
tex.set_editor_property("adjust_saturation", 0.45)
unreal.log_warning("PARIS_BALLAST texture saved %s" % eal.save_loaded_asset(tex, False))
mi = unreal.load_asset(DIR + "/MI_Paris_Ballast") or unreal.AssetToolsHelpers.get_asset_tools().create_asset("MI_Paris_Ballast", DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
lib.clear_all_material_instance_parameters(mi)
lib.set_material_instance_parent(mi, unreal.load_asset("/Game/LowPolyForest/Materials/MI_Gravel_01"))
lib.set_material_instance_texture_parameter_value(mi, "Albedo", tex)
lib.update_material_instance(mi)
unreal.log_warning("PARIS_BALLAST saved %s parent %s albedo %s" % (eal.save_loaded_asset(mi, False), mi.get_editor_property("parent").get_name(), lib.get_material_instance_texture_parameter_value(mi, "Albedo").get_name()))
mesh = unreal.load_asset(DIR + "/Meshes/SM_Paris_YardTrack") or eal.duplicate_asset("/Game/RTS_Survival/Meshes/Civilian/Rails/SM_RTS_Railway_Track_01", DIR + "/Meshes/SM_Paris_YardTrack")
for k, slot in enumerate(mesh.static_materials):                              # as the material of the mesh: set on the instances it turned the whole track into a flat grey sheet
    if "Gravel" in slot.material_interface.get_name() or "Ballast" in slot.material_interface.get_name():
        mesh.set_material(k, mi)
nanite = mesh.get_editor_property("nanite_settings")
unreal.log_warning("PARIS_BALLAST track saved %s mats %s nanite %s" % (eal.save_loaded_asset(mesh, False), [m.material_interface.get_name() for m in mesh.static_materials], nanite.get_editor_property("enabled")))

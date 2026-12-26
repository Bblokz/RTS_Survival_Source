"""Commandlet step: MI_Paris_YardTrack, the bought track with dirty brown sleepers and a dull rail head: a child of its material with an own picture (Saved/Paris/terrain/texsrc/T_Paris_YardTrack.tga).
Set on SM_Paris_YardTrack only; the bought mesh and material stay as they are.  Imports only what is not there yet."""
import unreal

DIR = "/Game/RTS_Survival/Blueprints/Environment/Paris/Terrain"
lib, eal = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
tex = unreal.load_asset(DIR + "/T_Paris_YardTrack")
if tex is None:
    task = unreal.AssetImportTask()
    for k, v in dict(filename="D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/texsrc/T_Paris_YardTrack.tga", destination_path=DIR, destination_name="T_Paris_YardTrack", automated=True, save=False).items():
        task.set_editor_property(k, v)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.load_asset(DIR + "/T_Paris_YardTrack")
unreal.log_warning("PARIS_TRACK texture saved %s size %s" % (eal.save_loaded_asset(tex, False), tex.blueprint_get_size_x()))
base = unreal.load_asset("/Game/LowPolyForest/Materials/MI_Railway_Track_01")
mi = unreal.load_asset(DIR + "/MI_Paris_YardTrack") or unreal.AssetToolsHelpers.get_asset_tools().create_asset("MI_Paris_YardTrack", DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
lib.set_material_instance_parent(mi, base)
lib.set_material_instance_texture_parameter_value(mi, "Albedo", tex)
lib.update_material_instance(mi)
unreal.log_warning("PARIS_TRACK saved %s parent %s albedo %s" % (eal.save_loaded_asset(mi, False), mi.get_editor_property("parent").get_name(), lib.get_material_instance_texture_parameter_value(mi, "Albedo").get_name()))
mesh = unreal.load_asset(DIR + "/Meshes/SM_Paris_YardTrack")
for k, slot in enumerate(mesh.static_materials):
    if "Railway_Track" in slot.material_interface.get_name():
        mesh.set_material(k, mi)
unreal.log_warning("PARIS_TRACK mesh saved %s mats %s" % (eal.save_loaded_asset(mesh, False), [m.material_interface.get_name() for m in mesh.static_materials]))

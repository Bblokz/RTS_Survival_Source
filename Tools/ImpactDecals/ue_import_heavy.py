"""Imports the heavy crater atlas (gen_heavy_atlas.py) and builds MI_HeavyImpactDecal, headless. The master material and
the shell and bomb assets are only read.

  HEAVY_ATLAS_DIR=<folder with T_HeavyImpact_*.png> UnrealEditor-Cmd.exe RTS_Survival.uproject \
      -run=pythonscript -script=<this file> -unattended -nullrhi
"""
import os
import unreal

FOLDER = '/Game/RTS_Survival/Materials/Decals/LandscapeImpacts'
MI_NAME = 'MI_HeavyImpactDecal'
ATLAS = os.environ.get('HEAVY_ATLAS_DIR', 'D:/UE5Projects/RTS_Survival/Saved/ImpactDecals/heavy_r2')
MEL, EAL = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()


def save(path):
    if not EAL.save_asset(path, only_if_is_dirty=False):
        raise RuntimeError('save failed ' + path)
    unreal.log('HEAVY_IMPORT saved ' + path)


def texture(name, srgb, compression):
    task = unreal.AssetImportTask()
    for key, value in dict(filename='%s/%s.png' % (ATLAS, name), destination_path=FOLDER, destination_name=name,
                           automated=True, replace_existing=True, save=False).items():
        task.set_editor_property(key, value)
    TOOLS.import_asset_tasks([task])
    tex = unreal.load_asset(FOLDER + '/' + name)
    if tex is None:
        raise RuntimeError('import failed ' + name)
    for key, value in dict(srgb=srgb, compression_settings=compression, lod_group=unreal.TextureGroup.TEXTUREGROUP_WORLD,
                           address_x=unreal.TextureAddress.TA_CLAMP, address_y=unreal.TextureAddress.TA_CLAMP,
                           virtual_texture_streaming=False,
                           mip_gen_settings=unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP).items():
        tex.set_editor_property(key, value)
    save(FOLDER + '/' + name)
    unreal.log('HEAVY_IMPORT %s %dx%d' % (name, tex.blueprint_get_size_x(), tex.blueprint_get_size_y()))
    return tex


bco = texture('T_HeavyImpact_BCO', True, unreal.TextureCompressionSettings.TC_DEFAULT)
nrs = texture('T_HeavyImpact_NRS', False, unreal.TextureCompressionSettings.TC_MASKS)
path = FOLDER + '/' + MI_NAME
if EAL.does_asset_exist(path):
    mi = unreal.load_asset(path)
else:
    mi = TOOLS.create_asset(MI_NAME, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
MEL.set_material_instance_parent(mi, unreal.load_asset(FOLDER + '/M_LandscapeImpactDecal'))
MEL.set_material_instance_texture_parameter_value(mi, 'ImpactBCO', bco)
MEL.set_material_instance_texture_parameter_value(mi, 'ImpactNRS', nrs)
MEL.update_material_instance(mi)
save(path)
for name in ('ImpactBCO', 'ImpactNRS'):
    unreal.log('HEAVY_IMPORT %s = %s' % (name, MEL.get_material_instance_texture_parameter_value(mi, name).get_path_name()))
unreal.log('HEAVY_IMPORT done')

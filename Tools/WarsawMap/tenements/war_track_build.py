"""Tram-track decals: two textures and eight instances of M_BerlinRubbleDecal (read, not changed). ten_cmd.sh war_track_build.py track -nullrhi"""
import unreal

SRC = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/tenements/textures/'
ROOT = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Tenements/'
MASTER = '/Game/RTS_Survival/Blueprints/Environment/Berlin/RubbleDecals/M_BerlinRubbleDecal'
EAL, MEL, AT = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools()
problems = []


def texture(name, srgb, compression):
    task = unreal.AssetImportTask()
    for k, v in dict(filename=SRC + name + '.png', destination_path=ROOT + 'Textures', destination_name=name, automated=True, replace_existing=True, save=False).items():
        task.set_editor_property(k, v)
    AT.import_asset_tasks([task])
    tex = unreal.load_asset(ROOT + 'Textures/' + name)
    for k, v in dict(srgb=srgb, compression_settings=compression, lod_group=unreal.TextureGroup.TEXTUREGROUP_WORLD, address_x=unreal.TextureAddress.TA_CLAMP,
                     address_y=unreal.TextureAddress.TA_CLAMP, virtual_texture_streaming=False).items():
        tex.set_editor_property(k, v)
    if not EAL.save_asset(ROOT + 'Textures/' + name, only_if_is_dirty=False):
        problems.append('save ' + name)
    return tex


bco = texture('T_WAR_Track_BCO', True, unreal.TextureCompressionSettings.TC_DEFAULT)
nrs = texture('T_WAR_Track_NRS', False, unreal.TextureCompressionSettings.TC_MASKS)
master = unreal.load_asset(MASTER)
for i in range(8):
    name = 'MI_WAR_Track_%s_%d' % ('End' if i >= 4 else 'Mid', i % 4)
    path = ROOT + 'Materials/' + name
    mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else AT.create_asset(name, ROOT + 'Materials', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, master)
    MEL.set_material_instance_scalar_parameter_value(mi, 'Cell', float(i))
    MEL.set_material_instance_texture_parameter_value(mi, 'RubbleBCO', bco)
    MEL.set_material_instance_texture_parameter_value(mi, 'RubbleNRS', nrs)
    MEL.update_material_instance(mi)
    if MEL.get_material_instance_texture_parameter_value(mi, 'RubbleBCO') != bco or MEL.get_material_instance_scalar_parameter_value(mi, 'Cell') != i:
        problems.append('parameters ' + name)
    if not EAL.save_asset(path, only_if_is_dirty=False):
        problems.append('save ' + name)
# torn-up setts over the ends of the tracks: Berlin's decal, as dark as the track
path = ROOT + 'Materials/MI_WAR_Track_Torn'
mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else AT.create_asset('MI_WAR_Track_Torn', ROOT + 'Materials', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
MEL.set_material_instance_parent(mi, master)
MEL.set_material_instance_scalar_parameter_value(mi, 'Cell', 11.0)
for name in ('BedTint', 'PieceTint'):
    MEL.set_material_instance_vector_parameter_value(mi, name, unreal.LinearColor(.33, .33, .33, 1))
MEL.update_material_instance(mi)
if not EAL.save_asset(path, only_if_is_dirty=False):
    problems.append('save MI_WAR_Track_Torn')
unreal.log_warning('WAR_TEN TRACK done, problems %s' % problems)

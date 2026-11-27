"""Imports the rendered objective emblems (Major A steel heater, Bonus B diamond plate; picked 2026-11-26).

Run headless:
  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script="<this file>" -unattended -nullrhi -nosplash -nosound

Makes, in the ObjectivePlates folder:
  T_ObjectiveEmblem_Major / _Bonus   UI textures with mips (Slate samples them through the material, so they stay
                                     clean when the 512 px render is drawn at ~70 px).
  M_UI_ObjectiveEmblem               UI material: texture * widget tint, alpha from the texture.
  MI_ObjectiveEmblem_Major / _Bonus  one instance per texture; UMissionObjectivePlateSettings points at these.
The PNGs come from crop_emblems.py (Blender source: Saved/ObjectiveEmblemDesigns/build_emblems.py).
"""
import os

import unreal

FOLDER = '/Game/RTS_Survival/Blueprints/Missions/MissionUI/ObjectivePlates'
PNG_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'Emblems')
TEXTURES = ['T_ObjectiveEmblem_Major', 'T_ObjectiveEmblem_Bonus']
MATERIAL = 'M_UI_ObjectiveEmblem'
INSTANCES = {'MI_ObjectiveEmblem_Major': 'T_ObjectiveEmblem_Major', 'MI_ObjectiveEmblem_Bonus': 'T_ObjectiveEmblem_Bonus'}
PARAM = 'Emblem'

lib = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def import_textures():
    tasks = []
    for name in TEXTURES:
        task = unreal.AssetImportTask()
        task.filename = os.path.join(PNG_DIR, name + '.png')
        task.destination_path = FOLDER
        task.destination_name = name
        task.replace_existing = True
        task.automated = True
        task.save = False
        tasks.append(task)
    tools.import_asset_tasks(tasks)
    for name in TEXTURES:
        path = f'{FOLDER}/{name}'
        tex = unreal.load_asset(path)
        tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_BC7)
        tex.set_editor_property('srgb', True)
        tex.set_editor_property('never_stream', True)
        tex.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
        assets.save_asset(path, only_if_is_dirty=False)
        unreal.log(f'OBJECTIVE_EMBLEM texture {path} {tex.blueprint_get_size_x()}x{tex.blueprint_get_size_y()}')


def build_material():
    path = f'{FOLDER}/{MATERIAL}'
    if assets.does_asset_exist(path):
        material = unreal.load_asset(path)
        lib.delete_all_material_expressions(material)
    else:
        material = tools.create_asset(MATERIAL, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property('material_domain', unreal.MaterialDomain.MD_UI)
    material.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)

    sample = lib.create_material_expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -700, 0)
    sample.set_editor_property('parameter_name', PARAM)
    sample.set_editor_property('texture', unreal.load_asset(f'{FOLDER}/{TEXTURES[0]}'))
    sample.set_editor_property('sampler_source', unreal.SamplerSourceMode.SSM_CLAMP_WORLD_GROUP_SETTINGS)
    tint = lib.create_material_expression(material, unreal.MaterialExpressionVertexColor, -700, 300)
    rgb = lib.create_material_expression(material, unreal.MaterialExpressionMultiply, -300, 0)
    alpha = lib.create_material_expression(material, unreal.MaterialExpressionMultiply, -300, 200)
    lib.connect_material_expressions(sample, 'RGB', rgb, 'A')
    lib.connect_material_expressions(tint, '', rgb, 'B')
    lib.connect_material_expressions(sample, 'A', alpha, 'A')
    lib.connect_material_expressions(tint, 'A', alpha, 'B')
    lib.connect_material_property(rgb, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.connect_material_property(alpha, '', unreal.MaterialProperty.MP_OPACITY)
    lib.recompile_material(material)
    assets.save_asset(path, only_if_is_dirty=False)
    return material


def build_instances(material):
    for name, texture in INSTANCES.items():
        path = f'{FOLDER}/{name}'
        if assets.does_asset_exist(path):
            instance = unreal.load_asset(path)
        else:
            instance = tools.create_asset(name, FOLDER, unreal.MaterialInstanceConstant,
                                          unreal.MaterialInstanceConstantFactoryNew())
        lib.set_material_instance_parent(instance, material)
        lib.set_material_instance_texture_parameter_value(instance, PARAM, unreal.load_asset(f'{FOLDER}/{texture}'))
        lib.update_material_instance(instance)
        assets.save_asset(path, only_if_is_dirty=False)
        unreal.log(f'OBJECTIVE_EMBLEM instance {path}')


import_textures()
build_instances(build_material())
unreal.log('OBJECTIVE_EMBLEM done')

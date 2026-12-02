"""Imports Scrim/T_ObjectiveScrim.png (from make_objective_scrim.py) as the plateless objective scrim texture.

Run headless:
  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script="<this file>" -unattended -nullrhi -nosplash -nosound

Makes T_ObjectiveScrim in the ObjectivePlates folder (always cooked). UMissionObjectivePlateSettings::ScrimTexture points
at it; Slate draws it directly as a 9-slice box brush, so no material is needed.
"""
import os

import unreal

FOLDER = '/Game/RTS_Survival/Blueprints/Missions/MissionUI/ObjectivePlates'
NAME = 'T_ObjectiveScrim'
PNG = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'Scrim', NAME + '.png')

task = unreal.AssetImportTask()
task.filename = PNG
task.destination_path = FOLDER
task.destination_name = NAME
task.replace_existing = True
task.automated = True
task.save = False
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

path = f'{FOLDER}/{NAME}'
texture = unreal.load_asset(path)
texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
texture.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
# Uncompressed: block compression bands a soft alpha ramp this small.
texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
texture.set_editor_property('srgb', True)
texture.set_editor_property('never_stream', True)
texture.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP)
texture.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
unreal.log(f'OBJECTIVE_SCRIM texture {path} {texture.blueprint_get_size_x()}x{texture.blueprint_get_size_y()}')

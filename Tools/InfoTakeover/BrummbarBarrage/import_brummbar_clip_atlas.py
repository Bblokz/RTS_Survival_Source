"""Imports the Brummbar Barrage clip atlas (Saved/InfoTakeover/BrummbarBarrage/T_BrummbarBarrage_ClipAtlas.png, from
make_clip_atlas.py --clip BrummbarBarrage) into GameUI/InfoTakeover/WespeBarrage as T_BrummbarBarrage_ClipAtlas, with the
same texture settings as the Wespe atlas. UW_WespeBarrageTakeover shows it to every division but the Strike Division;
its grid is in C++ (WespeBarrageTakeoverPrivate::BrummbarClip*), so re-check those when the json changes.

Run headless: UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file>
-unattended -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate. Grep BRUMMBAR_BARRAGE_ASSET.
"""
import json
import os

import unreal

TARGET_FOLDER = '/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/WespeBarrage'
TEXTURE_NAME = 'T_BrummbarBarrage_ClipAtlas'
SAVED = os.path.join(unreal.Paths.project_saved_dir(), 'InfoTakeover', 'BrummbarBarrage')
TEXTURE_SOURCE = os.path.join(SAVED, TEXTURE_NAME + '.png')
ATLAS_INFO = os.path.join(SAVED, 'clip_atlas.json')


def log(message):
    unreal.log('BRUMMBAR_BARRAGE_ASSET ' + message)


def import_texture():
    if not os.path.isfile(TEXTURE_SOURCE):
        raise RuntimeError('BRUMMBAR_BARRAGE_ASSET missing atlas ' + TEXTURE_SOURCE)
    task = unreal.AssetImportTask()
    task.filename = TEXTURE_SOURCE
    task.destination_path = TARGET_FOLDER
    task.destination_name = TEXTURE_NAME
    task.replace_existing = True
    task.automated = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = unreal.load_asset(TARGET_FOLDER + '/' + TEXTURE_NAME)
    if texture is None:
        raise RuntimeError('BRUMMBAR_BARRAGE_ASSET texture import failed')
    texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property('never_stream', True)
    texture.set_editor_property('srgb', True)
    texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_DEFAULT)
    texture.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP)
    texture.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
    saved = unreal.EditorAssetLibrary.save_asset(TARGET_FOLDER + '/' + TEXTURE_NAME, False)
    with open(ATLAS_INFO) as handle:
        atlas = json.load(handle)
    log('texture %dx%d saved: %s; grid %s x %s, %s frames (must match the C++ BrummbarClip* constants)' % (
        texture.blueprint_get_size_x(), texture.blueprint_get_size_y(), saved, atlas['columns'], atlas['rows'],
        atlas['frames']))


import_texture()

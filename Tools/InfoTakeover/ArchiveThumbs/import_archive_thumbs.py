"""Imports the archive pictures from make_archive_thumbs.py into GameUI/InfoTakeover/ArchiveThumbs as UI textures
(no mips, never streamed: the archive shows them at 128 x 128 and only C++ soft references point at them, so the
always-cooked InfoTakeover folder is what ships them).

Run headless (import_archive_thumbs.sh); re-running replaces the textures. ARCHIVE_THUMBS_ONLY=Repair,DigIn imports
only those kinds, so a new takeover's picture does not touch the others.
"""
import glob
import os

import unreal

TARGET_FOLDER = '/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/ArchiveThumbs'
SOURCE_DIR = os.path.join(unreal.Paths.project_saved_dir(), 'InfoTakeover', 'ArchiveThumbs')


def log(message):
    unreal.log('ARCHIVE_THUMBS ' + message)


def import_texture(source_file):
    name = os.path.splitext(os.path.basename(source_file))[0]
    task = unreal.AssetImportTask()
    task.filename = source_file
    task.destination_path = TARGET_FOLDER
    task.destination_name = name
    task.replace_existing = True
    task.automated = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    asset_path = TARGET_FOLDER + '/' + name
    texture = unreal.load_asset(asset_path)
    if texture is None:
        raise RuntimeError('ARCHIVE_THUMBS import failed: ' + source_file)
    texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property('never_stream', True)
    texture.set_editor_property('srgb', True)
    texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    texture.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP)
    texture.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
    saved = unreal.EditorAssetLibrary.save_asset(asset_path, False)
    log('%s %dx%d saved: %s' % (name, texture.blueprint_get_size_x(), texture.blueprint_get_size_y(), saved))


def main():
    sources = sorted(glob.glob(os.path.join(SOURCE_DIR, 'T_ArchiveThumb_*.png')))
    only = [kind.strip() for kind in os.environ.get('ARCHIVE_THUMBS_ONLY', '').split(',') if kind.strip()]
    if only:
        sources = [s for s in sources if os.path.basename(s)[len('T_ArchiveThumb_'):-len('.png')] in only]
    if not sources:
        raise RuntimeError('ARCHIVE_THUMBS no pictures in ' + SOURCE_DIR + '; run make_archive_thumbs.py first')
    for source_file in sources:
        import_texture(source_file)
    log('DONE %d textures' % len(sources))


main()

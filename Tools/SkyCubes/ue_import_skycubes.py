"""Imports the sky cube DDS files rendered by skycube.py into /Game/RTS_Survival/Materials/CubeMaps.

Each RTS_<Look>Cube_Tex.dds in Saved/SkyCubes becomes a TextureCube with the same texture settings as the existing
RTS_DesertCube_Tex, then is exported back to a long-lat .hdr in Saved/SkyCubes/Verify so the result can be compared
with the generator's own preview (catches face order or orientation mistakes).

Set SKYCUBE_ONLY=<Look> to import a single look.

The export renders on the GPU, so do not pass -nullrhi (it asserts in the cube unwrap).

Run: UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script="<this file>" -unattended
     -AllowCommandletRendering -RenderOffscreen
"""
import glob
import os

import unreal

SOURCE_DIR = 'D:/UE5Projects/RTS_Survival/Saved/SkyCubes'
VERIFY_DIR = SOURCE_DIR + '/Verify'
DESTINATION = '/Game/RTS_Survival/Materials/CubeMaps'
REFERENCE = DESTINATION + '/RTS_DesertCube_Tex'
COPIED_SETTINGS = ('compression_settings', 'mip_gen_settings', 'lod_group', 'srgb', 'never_stream')
eal = unreal.EditorAssetLibrary


def import_cube(dds_path, reference):
    name = os.path.splitext(os.path.basename(dds_path))[0]
    task = unreal.AssetImportTask()
    task.filename = dds_path
    task.destination_path = DESTINATION
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = unreal.load_asset(DESTINATION + '/' + name)
    if texture is None or texture.get_class().get_name() != 'TextureCube':
        unreal.log_error('SKYCUBE %s: import failed or not a TextureCube' % name)
        return
    for setting in COPIED_SETTINGS:
        if reference is not None:
            texture.set_editor_property(setting, reference.get_editor_property(setting))
    saved = eal.save_asset(DESTINATION + '/' + name, only_if_is_dirty=False)
    export = unreal.AssetExportTask()
    export.object = texture
    export.filename = '%s/%s.hdr' % (VERIFY_DIR, name)
    export.automated = True
    export.prompt = False
    export.replace_identical = True
    exported = unreal.Exporter.run_asset_export_task(export)
    unreal.log('SKYCUBE %s: saved=%s exported=%s %s' % (
        name, saved, exported, ' '.join('%s=%s' % (s, texture.get_editor_property(s)) for s in COPIED_SETTINGS)))


def main():
    reference = unreal.load_asset(REFERENCE)
    if reference is None:
        unreal.log_warning('SKYCUBE reference %s missing, keeping import defaults' % REFERENCE)
    else:
        unreal.log('SKYCUBE reference: ' + ' '.join(
            '%s=%s' % (s, reference.get_editor_property(s)) for s in COPIED_SETTINGS))
    only = os.environ.get('SKYCUBE_ONLY', '')
    for dds_path in sorted(glob.glob(SOURCE_DIR + '/RTS_*Cube_Tex.dds')):
        if only and ('RTS_%sCube_Tex' % only) not in dds_path:
            continue
        import_cube(dds_path.replace('\\', '/'), reference)


main()

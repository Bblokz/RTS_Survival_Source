"""Headless editor job (needs the C++ with EMinimapIconType::Convoy): imports Final/T_MinimapIcon_Convoy.png to
MiniMapIcons/T_MinimapIcon_Convoy (UI texture, no mips, like the Train and supply icons) and adds the CONVOY row to
DA_MinimapIcon. Every UConvoyDefinition defaults to the Convoy icon; the Ore convoy assets keep the default.
Log lines: CONVOY_ICON ...
"""
import os

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, 'Final', 'T_MinimapIcon_Convoy.png')
TEX_DIR = '/Game/RTS_Survival/Blueprints/GameUI/MiniMap/MiniMapIcons'
TEX_NAME = 'T_MinimapIcon_Convoy'
ICONS = '/Game/RTS_Survival/Blueprints/GameUI/MiniMap/MiniMapIcons/DA_MinimapIcon'
ICON_SIZE = 30.0


def log(text):
    unreal.log_warning('CONVOY_ICON ' + text)


def import_texture():
    task = unreal.AssetImportTask()
    task.filename = SRC
    task.destination_path = TEX_DIR
    task.destination_name = TEX_NAME
    task.automated = True
    task.replace_existing = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = unreal.load_asset(TEX_DIR + '/' + TEX_NAME)
    if texture is None:
        return None
    texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    texture.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property('srgb', True)
    texture.set_editor_property('never_stream', True)
    log(f'texture saved={unreal.EditorAssetLibrary.save_loaded_asset(texture, False)} '
        f'{texture.blueprint_get_size_x()}x{texture.blueprint_get_size_y()}')
    return texture


def add_icon_row(texture):
    icons_asset = unreal.load_asset(ICONS)
    icons = icons_asset.get_editor_property('m_minimap_icons')
    before = len(icons)
    row = unreal.MinimapIcon()
    row.import_text('(M_SizeXY=%f,M_Texture="%s")' % (ICON_SIZE, texture.get_path_name()))
    icons[unreal.MinimapIconType.CONVOY] = row
    icons_asset.set_editor_property('m_minimap_icons', icons)
    icons_asset.modify()
    saved = unreal.EditorAssetLibrary.save_loaded_asset(icons_asset, False)
    after = icons_asset.get_editor_property('m_minimap_icons')
    log(f'DA_MinimapIcon saved={saved} rows {before}->{len(after)} '
        f'convoy={after[unreal.MinimapIconType.CONVOY].export_text()}')
    return saved


def check_definitions():
    for path in ['/Game/RTS_Survival/Maps/GerMissions/Ger_2ndOreMountains/DA_Convoy_Ore_%d' % i for i in range(1, 7)] + [
            '/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_OreViadukt/DA_Convoy_Field_OreViadukt']:
        definition = unreal.load_asset(path)
        icon = definition.get_editor_property('MinimapIcon') if definition else None
        log(f'definition {path.rsplit("/", 1)[-1]} icon={icon}')


def main():
    try:
        texture = import_texture()
        if texture is None:
            log('FAIL texture import')
            return
        add_icon_row(texture)
        check_definitions()
        log('done')
    except Exception as error:  # noqa: BLE001
        log('FAIL ' + repr(error))


main()

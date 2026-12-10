"""Headless editor job: imports Final/T_MinimapIcon_HeavyTankBattalion.png to
MiniMapIcons/T_MinimapIcon_HeavyTankBattalion (next to T_MinimapIcon_Convoy; UI texture, no mips, like the Convoy and
Train icons), then sets the DA_MinimapIcon row for EMinimapIconType::HeavyTankBattalion to it at M_SizeXY 32 (the
battalion's HeadingIcon is None, so the hexagon is the whole marker; use 24 if a chevron is ever drawn under it).
Log lines: HEAVY_BATTALION_ICON ...
"""
import os

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, 'Final', 'T_MinimapIcon_HeavyTankBattalion.png')
TEX_DIR = '/Game/RTS_Survival/Blueprints/GameUI/MiniMap/MiniMapIcons'
TEX_NAME = 'T_MinimapIcon_HeavyTankBattalion'
ICONS = '/Game/RTS_Survival/Blueprints/GameUI/MiniMap/MiniMapIcons/DA_MinimapIcon'
ICON_SIZE = 32.0


def log(text):
    unreal.log_warning('HEAVY_BATTALION_ICON ' + text)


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
        f'{texture.blueprint_get_size_x()}x{texture.blueprint_get_size_y()} path={texture.get_path_name()}')
    return texture


def add_icon_row(texture):
    """Same as the convoy row (ConvoyMiniMap/ue_apply_convoy_minimap_icon.py): a missing row draws nothing."""
    icons_asset = unreal.load_asset(ICONS)
    icons = icons_asset.get_editor_property('m_minimap_icons')
    before = len(icons)
    row = unreal.MinimapIcon()
    row.import_text('(M_SizeXY=%f,M_Texture="%s")' % (ICON_SIZE, texture.get_path_name()))
    icons[unreal.MinimapIconType.HEAVY_TANK_BATTALION] = row
    icons_asset.set_editor_property('m_minimap_icons', icons)
    icons_asset.modify()
    saved = unreal.EditorAssetLibrary.save_loaded_asset(icons_asset, False)
    after = icons_asset.get_editor_property('m_minimap_icons')
    log(f'DA_MinimapIcon saved={saved} rows {before}->{len(after)} '
        f'battalion={after[unreal.MinimapIconType.HEAVY_TANK_BATTALION].export_text()}')
    return saved


def main():
    try:
        if not os.path.isfile(SRC):
            log('FAIL missing ' + SRC)
            return
        texture = import_texture()
        if texture is None:
            log('FAIL texture import')
            return
        if not add_icon_row(texture):
            log('FAIL DA_MinimapIcon save')
            return
        log('done')
    except Exception as error:  # noqa: BLE001
        log('FAIL ' + repr(error))


main()

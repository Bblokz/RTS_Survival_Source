"""Headless one-shot editor job (2026-11-29): the rail assault minimap icon and the Berlin response force's minimap and
timer settings.

1. Imports rail_assault_icon/Final/T_MinimapIcon_Train.png to MiniMapIcons/T_MinimapIcon_Train (UI texture, no mips)
   and adds the EMinimapIconType::Train row (size 32) to DA_MinimapIcon (that enum value had no row).
2. DA_Berlin_ResponseForce: Train.GroupHeadingIcon = None, Train.GroupBadgeIcon = Train (one locomotive roundel per
   train group), bMarkRemainingPerGroup = True, bPerWaveTimer = True and the owner's prepare/next/last/survive/remaining
   texts (2026-11-29).
Needs the DebugGame DLL with these properties. Launch from PowerShell:
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject -nullrhi -ExecutePythonScript=<this file>
    -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -unattended -nosplash
Run it with the user editor closed: an open editor holds DA_MinimapIcon and DA_Berlin_ResponseForce (save error 32).
Results: RAIL_ASSAULT lines in the log (the touched fields before and after); the editor quits when done.
"""
import os

import unreal

# RAIL_DRY_RUN=1: no import and no save; only logs the Berlin fields before and after the changes (in memory).
DRY_RUN = os.environ.get('RAIL_DRY_RUN') == '1'
SRC = 'D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/mission/rail_assault_icon/Final/T_MinimapIcon_Train.png'
TEX_DIR = '/Game/RTS_Survival/Blueprints/GameUI/MiniMap/MiniMapIcons'
TEX_NAME = 'T_MinimapIcon_Train'
ICONS = '/Game/RTS_Survival/Blueprints/GameUI/MiniMap/MiniMapIcons/DA_MinimapIcon'
DATA = '/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets/DA_Berlin_ResponseForce'
ICON_SIZE = 32.0

TEXTS = {
    'prepare_timer_text': 'Rail assault arrives in',
    'prepare_objective_title': 'Brace for the rail assault',
    'prepare_objective_description': 'Soviet patrols are already attacking your base. When the timer runs out, the '
                                     'response force arrives by train at the rail yard and storms your HQ.',
    'next_wave_timer_text': 'Next train ({Next}/{Total}) in',
    'last_wave_timer_text': 'Last train: hold out',
    'survive_objective_title': 'Hold out against the rail assault',
    'survive_objective_description': 'Soviet trains keep unloading troops at the rail yard. Hold your HQ until the '
                                     'last train has come, then destroy what is left of the response force.',
    'remaining_objective_title': 'Kill remaining Soviet forces',
    'remaining_objective_description': 'The rail assault is broken. Destroy the Soviet units still on the map; they '
                                       'are marked on the minimap.',
}


def log(text):
    unreal.log_warning('RAIL_ASSAULT ' + text)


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
    # Same settings as the wave and supply icons: UI texture, no mips, sRGB, not streamed.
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
    icons[unreal.MinimapIconType.TRAIN] = row
    icons_asset.set_editor_property('m_minimap_icons', icons)
    icons_asset.modify()
    saved = unreal.EditorAssetLibrary.save_loaded_asset(icons_asset, False)
    after = icons_asset.get_editor_property('m_minimap_icons')
    log(f'DA_MinimapIcon saved={saved} rows {before}->{len(after)} train={after[unreal.MinimapIconType.TRAIN].export_text()}')
    return saved


def dump(data):
    """The fields this job sets, plus the timer fields it must not change."""
    train = data.get_editor_property('train')
    fields = {name: str(data.get_editor_property(name)) for name in TEXTS}
    fields['survive_timer_text'] = str(data.get_editor_property('survive_timer_text'))
    fields['per_wave_timer'] = data.get_editor_property('per_wave_timer')
    fields['mark_remaining_per_group'] = data.get_editor_property('mark_remaining_per_group')
    fields['mark_attack_groups_on_mini_map'] = data.get_editor_property('mark_attack_groups_on_mini_map')
    fields['remaining_unit_icon'] = data.get_editor_property('remaining_unit_icon')
    fields['train.group_heading_icon'] = train.get_editor_property('group_heading_icon')
    fields['train.group_badge_icon'] = train.get_editor_property('group_badge_icon')
    return fields


def set_berlin():
    data = unreal.load_asset(DATA)
    log(f'BEFORE {dump(data)}')
    train = data.get_editor_property('train')
    train.set_editor_property('group_heading_icon', unreal.MinimapIconType.NONE)
    train.set_editor_property('group_badge_icon', unreal.MinimapIconType.TRAIN)
    data.set_editor_property('train', train)
    # The train icon and the per-group marking both ride on the attack group markers.
    data.set_editor_property('mark_attack_groups_on_mini_map', True)
    data.set_editor_property('mark_remaining_per_group', True)
    data.set_editor_property('per_wave_timer', True)
    for name, text in TEXTS.items():
        data.set_editor_property(name, unreal.Text(text))
    log(f'AFTER {dump(data)}')
    if DRY_RUN:
        log('dry run: not saved')
        return True
    data.modify()
    saved = unreal.EditorAssetLibrary.save_loaded_asset(data, False)
    log(f'DA_Berlin_ResponseForce saved={saved}')
    return saved


def main():
    ok = False
    try:
        if DRY_RUN:
            ok = set_berlin()
        else:
            # Berlin points at the Train row, so it is only changed once that row is saved.
            texture = import_texture()
            ok = texture is not None and add_icon_row(texture)
            ok = ok and set_berlin()
    except Exception as error:  # noqa
        log(f'ERROR {error!r}')
    log('RESULT ' + ('OK' if ok else 'FAIL'))
    unreal.SystemLibrary.quit_editor()


main()

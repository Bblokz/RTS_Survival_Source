"""Gives the supply flags and listening stations on the minimap their team colour part (DA_MinimapIcon).
Headless, on a build whose FMinimapIcon has M_TeamColorTexture; safe to run again. Run ue_faction_logos.py first: it
imports the T_MinimapIcon_*_Team textures. Prints MINIMAP_TEAM lines, the last one MINIMAP_TEAM RESULT OK|FAIL.
"""
import re
import unreal

FOLDER = '/Game/RTS_Survival/Blueprints/GameUI/MiniMap/MiniMapIcons/'
DATA_ASSET = FOLDER + 'DA_MinimapIcon'


def main():
    asset = unreal.load_asset(DATA_ASSET)
    icons = asset.get_editor_property('m_minimap_icons')
    done, missing = 0, []
    for key in list(icons.keys()):
        row = icons[key]
        text = row.export_text()
        found = re.search(r'/(T_MinimapIcon_(?:SupplyFlag|DFStation)_\w+)\.', text)
        if not found:
            continue
        folder = 'Supply/' if 'SupplyFlag' in found.group(1) else 'DFStation/'
        name = found.group(1) + '_Team'
        overlay = unreal.load_asset(FOLDER + folder + name)
        if overlay is None:
            missing.append(name)
            continue
        # The field is not editable on instances, so the row is written as text.
        new_row = unreal.MinimapIcon()
        new_row.import_text('(M_SizeXY=%f,M_Texture="%s",M_TeamColorTexture="%s")' % (
            row.get_editor_property('m_size_xy'), row.get_editor_property('m_texture').get_path_name(),
            overlay.get_path_name()))
        icons[key] = new_row
        done += 1
    asset.set_editor_property('m_minimap_icons', icons)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    for key, row in asset.get_editor_property('m_minimap_icons').items():
        if '_Team' in row.export_text():
            unreal.log('MINIMAP_TEAM %s -> %s' % (key, row.export_text()))
    unreal.log('MINIMAP_TEAM rows=%d missing=%s saved=%s' % (done, missing, saved))
    return done == 9 and not missing and saved


try:
    unreal.log('MINIMAP_TEAM RESULT ' + ('OK' if main() else 'FAIL'))
except Exception as error:
    unreal.log_error('MINIMAP_TEAM RESULT FAIL %s' % error)

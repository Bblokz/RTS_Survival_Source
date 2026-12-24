"""Replaces the stand-in picture in T_WeaponUI_Nebelwerfer_150MM_TW with the launcher's own (WeaponIcons/render + compose) and
checks that the weapon table row still leads to it."""
import sys
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/Nebelwerfer')
from nw_common import *  # noqa: F403
FOLDER = '/Game/RTS_Survival/Textures/GameUI/WeaponUI/Rendered'
NAME = 'T_WeaponUI_Nebelwerfer_150MM_TW'
PROPS = ('compression_settings', 'lod_group', 'mip_gen_settings', 'srgb', 'never_stream', 'filter', 'address_x', 'address_y')
texture = unreal.load_asset(FOLDER + '/' + NAME)
before = {p: texture.get_editor_property(p) for p in PROPS}
task = unreal.AssetImportTask()
task.filename = PROJECT + 'Saved/WeaponIcons/icons/' + NAME + '.png'
task.destination_path, task.destination_name = FOLDER, NAME
task.automated = task.replace_existing = True
task.save = False
task.factory = unreal.TextureFactory()
AT.import_asset_tasks([task])
texture = unreal.load_asset(FOLDER + '/' + NAME)
for prop, value in before.items():
    texture.set_editor_property(prop, value)
save(FOLDER + '/' + NAME)
table = unreal.load_asset('/Game/RTS_Survival/Blueprints/GameUI/WeaponUI/WeaponUI_Data')
text = unreal.DataTableFunctionLibrary.export_data_table_to_csv_string(table)
row = [line for line in text.splitlines() if line.startswith('Nebelwerfer_150MM_TW')]
log('row', row, texture.blueprint_get_size_x(), texture.blueprint_get_size_y())
if not row or 'SB_WeaponUI_Nebelwerfer_150MM_TW' not in row[0]:
    fail('weapon table row', row)
finish('WICON')

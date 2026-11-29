"""Schuerzen rack UI: placard icon texture + slate brush and the DT_Items row (name, tooltip, description, brush).
Runs in the editor that holds DT_Items (the shared editor; DT_Items rows are keyed by name, so the old DLL's missing enum
value does not matter): python <round folder>/Tools/uecp_call.py schuerzen_rack_ui_row.py. Rerun-safe."""
import csv
import io

import unreal

EAL = unreal.EditorAssetLibrary
DT = '/Game/RTS_Survival/Blueprints/GameUI/BuildingUI/ExpansionItems/DT_Items'
ICON_HOME = '/Game/RTS_Survival/Textures/GameUI/UnitIcons/Ger/BuildingExpansions'
TEMPLATE_BRUSH = '/Game/RTS_Survival/Blueprints/GameUI/BuildingUI/ExpansionOptions/SB_OptionImage_37mmFLak'
PNG = 'D:/UE_Assets/Icons/TrainingUI/Expansions/Ger/T_Ger_Bxp_MedFactorySchuerzenRack.png'
NAME = 'T_Ger_Bxp_MedFactorySchuerzenRack'
ROW_NAME = 'BTX_GerMedFactorySchuerzenRack'
ROW = {
    'Name': 'Schuerzen Rack',
    'Tooltip': 'Trained tanks get skirts',
    'Description': 'A Schuerzen loft and a hand-cranked davit on the hall roof. Tanks this factory trains while it '
                   'stands come out with <Text_Accent>add-on skirt armour</> that shells strip off before the hull.',
}

task = unreal.AssetImportTask()
task.filename = PNG
task.destination_path = ICON_HOME
task.destination_name = NAME
task.automated = True
task.replace_existing = True
task.save = False
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
texture = unreal.load_asset(ICON_HOME + '/' + NAME)
texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
texture.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
texture.set_editor_property('srgb', True)
print('texture saved', unreal.EditorLoadingAndSavingUtils.save_packages([texture.get_outermost()], False))
brush_path = ICON_HOME + '/' + NAME + '_Brush'
brush_asset = unreal.load_asset(brush_path) if EAL.does_asset_exist(brush_path) else None
if brush_asset is None:
    brush_asset = unreal.AssetToolsHelpers.get_asset_tools().duplicate_asset(NAME + '_Brush', ICON_HOME,
                                                                            unreal.load_asset(TEMPLATE_BRUSH))
brush = brush_asset.get_editor_property('brush')
brush.set_editor_property('resource_object', texture)
brush_asset.set_editor_property('brush', brush)
print('brush saved', unreal.EditorLoadingAndSavingUtils.save_packages([brush_asset.get_outermost()], False))

dt = unreal.load_asset(DT)
raw = unreal.DataTableFunctionLibrary.export_data_table_to_csv_string(dt)
reader = csv.reader(io.StringIO(raw))
header = next(reader)
rows = [r for r in reader if r]
index = {h: i for i, h in enumerate(header)}
by_name = {r[0]: r for r in rows}
before = len(rows)
row = by_name.get(ROW_NAME)
if row is None:
    row = list(by_name['BTX_GerMechDepotWurfrahmenShop'])
    row[0] = ROW_NAME
    rows.append(row)
for k, v in ROW.items():
    row[index[k]] = v
row[index['Built_ImageBrush']] = "/Script/Engine.SlateBrushAsset'%s.%s'" % (brush_path, NAME + '_Brush')
out = io.StringIO()
writer = csv.writer(out, lineterminator='\n')
writer.writerow(header)
writer.writerows(rows)
dt.modify()
problems = unreal.DataTableFunctionLibrary.fill_data_table_from_csv_string(dt, out.getvalue())
print('DT_Items rows', before, '->', len(rows), 'problems', problems, 'saved', unreal.EditorLoadingAndSavingUtils.save_packages([dt.get_outermost()], False))

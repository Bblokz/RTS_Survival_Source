"""Imports the composed weapon UI icons (compose_weapon_icons.py) and points WeaponUI_Data at them.

Per icon in Saved/WeaponIcons/icons/T_WeaponUI_<EWeaponName>.png:
- Texture2D  /Game/RTS_Survival/Textures/GameUI/WeaponUI/Rendered/T_WeaponUI_<name> (settings copied from a hand-made
  icon texture: UI group, no mips);
- SlateBrushAsset /Game/RTS_Survival/Blueprints/GameUI/WeaponUI/WeaponIcons/Rendered/SB_WeaponUI_<name> (brush copied
  from a hand-made icon brush, image swapped);
- WeaponUI_Data row <name> set to that brush. Rows that already show their own icon are left alone; only missing
  rows and rows on SB_DEFAULT / None are written.
Run headless (-nullrhi): "-ExecCmds=py <copy of this file>". Logs WEAPON_ICON_IMPORT lines, then quits.
"""
import json
import os

import unreal

ICON_DIR = "D:/UE5Projects/RTS_Survival/Saved/WeaponIcons/icons"
TEXTURE_FOLDER = "/Game/RTS_Survival/Textures/GameUI/WeaponUI/Rendered"
BRUSH_FOLDER = "/Game/RTS_Survival/Blueprints/GameUI/WeaponUI/WeaponIcons/Rendered"
TABLE = "/Game/RTS_Survival/Blueprints/GameUI/WeaponUI/WeaponUI_Data"
TEMPLATE_BRUSH = "/Game/RTS_Survival/Blueprints/GameUI/WeaponUI/WeaponIcons/Medium/WpUI_Ger_Turret_PanzerIV_Railgun_C_0_Brush"
DEFAULT_BRUSH_NAME = "SB_DEFAULT"
TEXTURE_PROPERTIES = ("compression_settings", "lod_group", "mip_gen_settings", "srgb", "never_stream",
                      "filter", "address_x", "address_y")
PREFIX = "T_WeaponUI_"


def icon_names():
    files = sorted(f for f in os.listdir(ICON_DIR) if f.startswith(PREFIX) and f.endswith(".png"))
    return [f[len(PREFIX):-len(".png")] for f in files]


def import_textures(names):
    """One task per file through the legacy TextureFactory: a batched Interchange import hung headless after the
    first texture."""
    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    for index, name in enumerate(names):
        task = unreal.AssetImportTask()
        task.filename = "%s/%s%s.png" % (ICON_DIR, PREFIX, name)
        task.destination_path = TEXTURE_FOLDER
        task.destination_name = PREFIX + name
        task.replace_existing = True
        task.automated = True
        task.save = False
        task.factory = unreal.TextureFactory()
        asset_tools.import_asset_tasks([task])
        unreal.log("WEAPON_ICON_IMPORT texture %d/%d %s" % (index + 1, len(names), name))


def copy_texture_settings(template_texture, texture):
    for prop in TEXTURE_PROPERTIES:
        try:
            texture.set_editor_property(prop, template_texture.get_editor_property(prop))
        except Exception:  # noqa: BLE001 - property missing on this engine version
            pass


def make_brush(name, texture, template_brush):
    path = "%s/SB_WeaponUI_%s" % (BRUSH_FOLDER, name)
    asset = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if asset is None:
        asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "SB_WeaponUI_" + name, BRUSH_FOLDER, unreal.SlateBrushAsset, None)
    brush = template_brush.get_editor_property("brush")
    # image_size stays the template's 198 x 90, the size compose_weapon_icons.py writes.
    brush.set_editor_property("resource_object", texture)
    asset.set_editor_property("brush", brush)
    return asset


def row_needs_icon(value):
    return value in (None, "", "None") or DEFAULT_BRUSH_NAME in value


def update_table(brushes):
    table = unreal.load_asset(TABLE)
    rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    column = [key for key in rows[0] if key != "Name"][0]
    by_name = {row["Name"]: row for row in rows}
    written = []
    for name, brush in brushes.items():
        reference = "/Script/Engine.SlateBrushAsset'%s'" % brush.get_path_name()
        row = by_name.get(name)
        if row is None:
            rows.append({"Name": name, column: reference})
            written.append(name)
            continue
        if row_needs_icon(row.get(column)):
            row[column] = reference
            written.append(name)
    unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(rows))
    unreal.EditorAssetLibrary.save_loaded_asset(table, False)
    return written


def main():
    names = icon_names()
    import_textures(names)
    template_brush = unreal.load_asset(TEMPLATE_BRUSH)
    template_texture = template_brush.get_editor_property("brush").get_editor_property("resource_object")
    brushes = {}
    for name in names:
        texture = unreal.load_asset("%s/%s%s" % (TEXTURE_FOLDER, PREFIX, name))
        if texture is None:
            unreal.log_error("WEAPON_ICON_IMPORT missing texture %s" % name)
            continue
        copy_texture_settings(template_texture, texture)
        unreal.EditorAssetLibrary.save_loaded_asset(texture, False)
        brushes[name] = make_brush(name, texture, template_brush)
        unreal.EditorAssetLibrary.save_loaded_asset(brushes[name], False)
    written = update_table(brushes)
    unreal.log("WEAPON_ICON_IMPORT textures %d brushes %d rows written %d: %s"
               % (len(names), len(brushes), len(written), written))


try:
    main()
finally:
    unreal.SystemLibrary.quit_editor()

"""Imports the panel's own icons and fills DA_UnitDescriptions (UUnitDescriptionCatalog), which the training, expansion and
selected unit descriptions read.

Sources: Saved/UnitDescriptions/bake.json (measured in game with -UnitDescriptionBake=<file>), unit_description_notes.py,
weapon_names.py and the icons of make_icons.py in D:/UE_Assets/Icons/UnitDescription.
Run: save_in_shared_editor.sh (or run_headless.sh fill_unit_descriptions.py when no editor or game is open).
Reports UNITDESC lines; saves only the catalog and new icons. Set REIMPORT_ICONS after make_icons.py changed a picture.
"""
import json
import types

import unreal

TOOLS = "D:/UE5Projects/RTS_Survival/Source/Tools/UnitDescriptions/"


def read_module(name):
    """Always the file as it is now: an editor that stays open would keep the first version it imported."""
    values = {}
    with open(TOOLS + name + ".py", encoding="utf-8") as handle:
        exec(handle.read(), values)
    return types.SimpleNamespace(**values)


try:
    import uecp
    # The editor link stops scripts that open more than 40 assets unless they say they need them all; this one does.
    uecp.allow_bulk_loads()
except ImportError:
    pass  # A headless run without the editor link has no such limit.
notes = read_module("unit_description_notes")
weapon_names = read_module("weapon_names")

BAKE = "D:/UE5Projects/RTS_Survival/Saved/UnitDescriptions/bake.json"
ICON_DIR = "D:/UE_Assets/Icons/UnitDescription"
ICON_FOLDER = "/Game/RTS_Survival/Textures/GameUI/UnitDescription"
CATALOG = "/Game/RTS_Survival/Blueprints/GameUI/UnitDescription/DA_UnitDescriptions"
UI = "/Game/RTS_Survival/Blueprints/GameUI/"
STAT = "/Game/RTS_Survival/Textures/GameUI/VariantSelection/T_VariantStat_"
TRAINING_TABLE = UI + "TrainingUI/DT_TrainingOptions"
PANEL_ICONS = ("FireRate", "Health", "Armor", "Speed")
REIMPORT_ICONS = False
problems = []


def log(text):
    unreal.log_warning("UNITDESC " + text)


def load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        problems.append("missing asset " + path)
    return asset


def import_icon(name):
    path = ICON_FOLDER + "/" + name
    task = unreal.AssetImportTask()
    task.filename = "%s/%s.png" % (ICON_DIR, name)
    task.destination_path = ICON_FOLDER
    task.destination_name = name
    task.factory = unreal.TextureFactory()
    task.replace_existing = True
    task.automated = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = load(path)
    if texture is None:
        return
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    # The panel draws these small, so they keep their mips.
    texture.set_editor_property("never_stream", True)
    unreal.EditorAssetLibrary.save_loaded_asset(texture, False)


def load_or_create_catalog():
    if unreal.EditorAssetLibrary.does_asset_exist(CATALOG):
        return unreal.load_asset(CATALOG)
    folder, name = CATALOG.rsplit("/", 1)
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.UnitDescriptionCatalog)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.UnitDescriptionCatalog, factory)


def ability_id(enum_name):
    """IdFireRockets -> unreal.AbilityID.ID_FIRE_ROCKETS, compared without underscores."""
    wanted = enum_name.replace("_", "").lower()
    for name in dir(unreal.AbilityID):
        if name.isupper() and name.replace("_", "").lower() == wanted:
            return getattr(unreal.AbilityID, name)
    problems.append("unknown ability " + enum_name)
    return None


def make(struct_class, **values):
    struct = struct_class()
    for name, value in values.items():
        struct.set_editor_property(name, value)
    return struct


def read_stats():
    with open(BAKE, encoding="utf-8") as handle:
        units = json.load(handle)["units"]
    stats = unreal.Map(unreal.Name, unreal.UnitDescriptionStats)
    used_weapons = set()
    for unit in units:
        weapons = []
        for weapon in unit["weapons"]:
            if weapon["weapon"] == "DEFAULT_WEAPON":
                continue
            used_weapons.add(weapon["weapon"])
            weapons.append(make(
                unreal.UnitDescriptionWeapon, weapon_row=unreal.Name(weapon["weapon"]), count=int(weapon["count"]),
                damage=weapon["damage"], armor_pen=weapon["armor_pen"], rounds_per_minute=weapon["rounds_per_minute"],
                table_damage=weapon["table_damage"], table_armor_pen=weapon["table_armor_pen"],
                table_rounds_per_minute=weapon["table_rounds_per_minute"]))
        abilities = []
        for ability in unit["abilities"]:
            identifier = ability_id(ability["id"])
            if identifier is not None:
                abilities.append(make(unreal.UnitAbilityEntry, ability_id=identifier, custom_type=int(ability["type"])))
        stats[unreal.Name(unit["key"])] = make(
            unreal.UnitDescriptionStats, weapons=weapons, abilities=abilities, health=unit["health"],
            front_armor_mm=unit["front_armor_mm"], speed_kmh=unit["speed_kmh"])
    for weapon in sorted(used_weapons):
        # Names in Unreal ignore upper and lower case.
        if weapon.lower() not in {name.lower() for name in weapon_names.WEAPON_NAMES}:
            problems.append("no name for weapon " + weapon)
    return stats


def read_option_pictures():
    """Training row name -> picture texture, from the training table."""
    table = load(TRAINING_TABLE)
    rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    pictures = {}
    for row in rows:
        for value in row.values():
            if isinstance(value, str) and "SlateBrushAsset'" in value:
                pictures[row["Name"]] = value.split("'")[1].split(".")[0]
                break
    return pictures


def read_notes(icons):
    option_pictures = read_option_pictures() if notes.PICTURES else {}
    result = unreal.Map(unreal.Name, unreal.UnitDescriptionNotes)
    for key in sorted(set(notes.EFFECTS) | set(notes.PICTURES) | set(notes.NO_HEALTH)):
        entry = unreal.UnitDescriptionNotes()
        entry.set_editor_property("effects", [
            make(unreal.UnitDescriptionEffect, icon=icons[icon], text=unreal.Text(text))
            for icon, text in notes.EFFECTS.get(key, [])])
        entry.set_editor_property("shows_health", key not in notes.NO_HEALTH)
        # Nothing the player builds from the base drives or lists front armor.
        entry.set_editor_property("shows_armor_and_speed", not key.startswith(("BTX_", "BXT_")))
        if key in notes.PICTURES:
            caption, rows = notes.PICTURES[key]
            textures = []
            for row in rows:
                brush_path = option_pictures.get(row)
                brush_asset = load(brush_path) if brush_path else None
                if brush_asset is None:
                    problems.append("no picture for " + row)
                    continue
                textures.append(brush_asset.get_editor_property("brush").get_editor_property("resource_object"))
            entry.set_editor_property("pictures_caption", unreal.Text(caption))
            entry.set_editor_property("pictures", textures)
        result[unreal.Name(key)] = entry
    return result


def font(typeface):
    info = unreal.SlateFontInfo()
    info.set_editor_property("font_object", load("/Engine/EngineFonts/Roboto"))
    info.set_editor_property("typeface_font_name", unreal.Name(typeface))
    return info


def main():
    own_icons = {ICON_FOLDER + "/T_UD_" + name for name in PANEL_ICONS}
    own_icons |= {path for path in notes.ICONS.values() if path.startswith(ICON_FOLDER + "/")}
    for path in sorted(own_icons):
        if REIMPORT_ICONS or not unreal.EditorAssetLibrary.does_asset_exist(path):
            import_icon(path.rsplit("/", 1)[1])
    icons = {key: load(path) for key, path in notes.ICONS.items()}
    names = unreal.Map(unreal.Name, unreal.Text)
    for weapon, name in weapon_names.WEAPON_NAMES.items():
        names[unreal.Name(weapon)] = unreal.Text(name)
    common = unreal.Set(unreal.AbilityID)
    for name in notes.COMMON_ABILITIES:
        identifier = ability_id(name)
        if identifier is not None:
            common.add(identifier)

    catalog = load_or_create_catalog()
    values = {
        "stats": read_stats(), "notes": read_notes(icons), "weapon_names": names, "common_abilities": common,
        "weapon_icon_table": load(UI + "WeaponUI/WeaponUI_Data"),
        "ability_card_table": load(UI + "ActionUI/Data/Buttons_DataTableb"),
        "tactical_icons": load("/Game/RTS_Survival/Textures/GameUI/UnitIcons/Tactical/Placard/DA_TacticalIconCatalog"),
        "energy_icon": icons["energy"], "expansion_slots_icon": icons["slots"],
        "damage_icon": load(STAT + "Damage"), "penetration_icon": load(STAT + "Penetration"),
        "fire_rate_icon": load(ICON_FOLDER + "/T_UD_FireRate"), "health_icon": load(ICON_FOLDER + "/T_UD_Health"),
        "armor_icon": load(ICON_FOLDER + "/T_UD_Armor"), "speed_icon": load(ICON_FOLDER + "/T_UD_Speed"),
        "heading_font": font("Bold"), "body_font": font("Regular"),
    }
    for name, value in values.items():
        catalog.set_editor_property(name, value)
    for problem in problems:
        log("PROBLEM " + problem)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(catalog, False)
    log("done units=%d notes=%d weapon_names=%d common=%d problems=%d saved=%s" % (
        len(values["stats"]), len(values["notes"]), len(names), len(common), len(problems), saved))


main()

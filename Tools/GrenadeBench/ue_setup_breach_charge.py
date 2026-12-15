"""Run with UnrealEditor-Cmd -run=pythonscript. Adds only the Breach Charge and cancel card entries."""
import copy
import csv
import io
import hashlib
import json
import re
from pathlib import Path
import unreal

table_path = "/Game/RTS_Survival/Blueprints/GameUI/ActionUI/Data/Buttons_DataTableb"
file = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())) / (table_path[6:] + ".uasset")
original_hash = hashlib.sha256(file.read_bytes()).digest()
table = unreal.load_asset(table_path)
lib = unreal.DataTableFunctionLibrary
# The packed table uses integer keys. Check the reflected enum whenever this editor has the new subtype.
key = "12"
subtype = getattr(unreal.GrenadeAbilityType, "BREACH_CHARGE", None)
if subtype is not None and str(subtype.value) != key:
    raise RuntimeError("Unexpected Breach Charge enum index")
rows = json.loads(lib.export_data_table_to_json_string(table))
before = copy.deepcopy(rows)
index = {row["Name"]: row for row in rows}
icons = "/Game/RTS_Survival/Textures/GameUI/ActionUI/"
changes = {
    "IdThrowGrenade": ("Breach Charge",
        "Choose a location. Infantry move there and plant a timed charge. The blast damages enemies and knocks nearby enemy infantry down. Allies are safe.",
        icons + "FieldConstruction/T_FieldConstruction_AntiInfantry"),
    "IdCancelThrowGrenade": ("Cancel Breach Charge",
        "Stop the squad before it plants the charge.", icons + "T_AB_CancelHEATGrenade"),
}

for name, (title, description, path) in changes.items():
    mapping = index[name]["CustomTypeMapping"]
    unreal.log(f"BREACH_CARD {name} existing keys {list(mapping)}")
    if key in mapping and title not in str(mapping[key]):
        raise RuntimeError(f"Existing key {key} belongs to another ability")
    texture = unreal.load_asset(path)
    if not isinstance(texture, unreal.Texture2D):
        raise RuntimeError(path)
    icon = f"/Script/Engine.Texture2D'{texture.get_path_name()}'"
    mapping[key] = (f'(CustomTitle=NSLOCTEXT("BreachCharge", "{name}Title", "<Text_Title>{title}</>"),'
                    f'CustomDescription=NSLOCTEXT("BreachCharge", "{name}Description", "{description}"),'
                    f'CustomIcon="{icon}")')

# Preserve the existing localized struct strings and all other card keys.
csv.field_size_limit(10000000)
data = list(csv.reader(io.StringIO(lib.export_data_table_to_csv_string(table))))
column = data[0].index("CustomTypeMapping")
added = 0
for row in data[1:]:
    if row[0] not in changes or f"({key}, (" in row[column]:
        continue
    entry = index[row[0]]["CustomTypeMapping"][key]
    row[column] = row[column][:-1] + f",({key}, {entry}))"
    added += 1
if added:
    buffer = io.StringIO()
    csv.writer(buffer).writerows(data)
    lib.fill_data_table_from_csv_string(table, buffer.getvalue())
after = json.loads(lib.export_data_table_to_json_string(table))
for row in after:
    if row["Name"] in changes:
        title, description, path = changes[row["Name"]]
        value = row["CustomTypeMapping"].pop(key)
        unreal.log(f"BREACH_CARD {row['Name']} {value}")
        if not all(token in str(value) for token in (title, description, path)):
            raise RuntimeError("Incomplete card readback")
for row in before:
    if row["Name"] in changes:
        row["CustomTypeMapping"].pop(key, None)
# Unreal wraps plain descriptions in a table localization key on CSV import.
for old, new in zip(before, after):
    if old["Name"] not in ("IdApplyBehaviour", "IdResearchTechnology"):
        continue
    for subkey, previous in old["CustomTypeMapping"].items():
        current = new["CustomTypeMapping"][subkey]
        plain = re.sub(r'NSLOCTEXT\("Buttons_DataTableb [^"]+", "[^"]+_CustomDescription", (".*?")\)', r'\1', current)
        if previous == plain:
            old["CustomTypeMapping"][subkey] = current
if after != before:
    for old, new in zip(before, after):
        if old != new:
            unreal.log_warning(f"BREACH_CARD changed {old['Name']} {[k for k in old if old[k] != new.get(k)]}")
    raise RuntimeError("Unrelated card fields changed. Refusing to save")
if hashlib.sha256(file.read_bytes()).digest() != original_hash:
    raise RuntimeError("The table changed on disk while importing")
if added and not unreal.EditorAssetLibrary.save_asset(table_path, only_if_is_dirty=False):
    raise RuntimeError("Card save failed")
unreal.log(f"BREACH_CARD PASS key={key} verified {len(before)} rows")

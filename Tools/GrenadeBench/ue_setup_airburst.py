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
key = "14"
assert str(unreal.GrenadeAbilityType.AIRBURST_FRAG.value) == key
rows = json.loads(lib.export_data_table_to_json_string(table))
before = copy.deepcopy(rows)
index = {row["Name"]: row for row in rows}
changes = {"IdThrowGrenade": ("Airburst Frag Grenade",
    "Choose a location. Grenades burst overhead and scatter fragments onto enemies behind low cover.",
    "/Game/RTS_Survival/Textures/GameUI/ActionUI/T_AB_F1Grenade")}

for name, (title, description, path) in changes.items():
    mapping = index[name]["CustomTypeMapping"]
    unreal.log(f"AIR_CARD {name} existing keys {list(mapping)}")
    if key in mapping and title not in str(mapping[key]):
        raise RuntimeError(f"Existing key {key} belongs to another ability")
    texture = unreal.load_asset(path)
    if not isinstance(texture, unreal.Texture2D):
        raise RuntimeError(path)
    icon = f"/Script/Engine.Texture2D'{texture.get_path_name()}'"
    mapping[key] = (f'(CustomTitle=NSLOCTEXT("AirburstFrag", "{name}Title", "<Text_Title>{title}</>"),'
                    f'CustomDescription=NSLOCTEXT("AirburstFrag", "{name}Description", "{description}"),'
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
        unreal.log(f"AIR_CARD {row['Name']} {value}")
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
            unreal.log_warning(f"AIR_CARD changed {old['Name']} {[k for k in old if old[k] != new.get(k)]}")
    raise RuntimeError("Unrelated card fields changed. Refusing to save")
if hashlib.sha256(file.read_bytes()).digest() != original_hash:
    raise RuntimeError("The table changed on disk while importing")
if added and not unreal.EditorAssetLibrary.save_asset(table_path, only_if_is_dirty=False):
    raise RuntimeError("Card save failed")
unreal.log(f"AIR_CARD PASS key={key} verified {len(before)} rows")

import unreal
root="/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
paths=["Ger_Heavy/TigerII/Ger_Vehicle_TigerII"+suffix for suffix in ("","_105","_Rocketeer")]+["Rus_Heavy/KV1/"+name for name in ("Rus_Vehicle_KV-1E","Rus_Vehicle_KV-1E_Soviet","Rus_Vehicle_KV-1_L11","Rus_Vehicle_KV-1_L11_Soviet","Siege/Rus_Vehicle_KV1_L11_Soviet_Siege","Rus_Vehicle_KV-1E_Transport","Rus_Vehicle_KV-1E_Harvest")]
sds=unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
lib=unreal.SubobjectDataBlueprintFunctionLibrary
def components(bp):
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        data=sds.k2_find_subobject_data_from_handle(h)
        obj=lib.get_object_for_blueprint(data,bp)
        if isinstance(obj,unreal.ActorComponent):
            yield h,obj

for i in [0,3,5,2,1,9,4,6,7]:
    bp=unreal.load_asset(root+paths[i])
    changed=False
    if i in (0,3,5) and not any(isinstance(c,unreal.AirburstFragComponent) for _,c in components(bp)):
        parent=sds.k2_gather_subobject_data_for_blueprint(bp)[0]
        handle,fail=sds.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=parent,new_class=unreal.AirburstFragComponent,blueprint_context=bp))
        if str(fail):
            raise RuntimeError(str(fail))
        sds.rename_subobject(handle,unreal.Text("AirburstFrag"))
        comp=lib.get_object(lib.get_data(handle))
        comp.set_editor_property("preferred_ability_index",11)
        changed=True
    if i==0:
        for h,c in list(components(bp)):
            if c.get_name().startswith("AttachedMortar"):
                parent=sds.k2_gather_subobject_data_for_blueprint(bp)[0]
                if not sds.delete_subobject(parent,h,bp):
                    raise RuntimeError("Cannot remove mortar")
                changed=True
    if i in (1,9):
        obj=unreal.get_default_object(bp.generated_class())
        prop="M_RemovedInheritedComponents"
        removed=list(obj.get_editor_property(prop))
        if "AirburstFrag" not in list(map(str,removed)):
            bp.modify()
            obj.set_editor_property(prop,removed+[unreal.Name("AirburstFrag")])
            changed=True
    if changed:
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        if not unreal.EditorAssetLibrary.save_loaded_asset(bp,False):
            raise RuntimeError(paths[i])
    unreal.log(f"AIRBP {i} {changed} {[str(c.get_name()) for _,c in components(bp) if isinstance(c,unreal.AirburstFragComponent)]}")

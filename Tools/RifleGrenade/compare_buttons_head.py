"""Compares Buttons_DataTableb against its committed copy (git show HEAD, placed at /Game/_RifleGrenadeTmp/Buttons_HEAD)
and logs every field that differs outside the two Schiessbecher cards. Deletes the temporary copy afterwards."""
import json

import unreal

CURRENT = "/Game/RTS_Survival/Blueprints/GameUI/ActionUI/Data/Buttons_DataTableb"
HEAD = "/Game/_RifleGrenadeTmp/Buttons_DataTableb"
CARD_KEYS = {"IdResearchTechnology": "36", "IdThrowGrenade": "15"}


def rows(path):
    table = unreal.load_asset(path)
    return {row["Name"]: row for row in
            json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))}


try:
    current, head = rows(CURRENT), rows(HEAD)
    differences = 0
    for name, old in head.items():
        new = current.get(name)
        if new is None:
            unreal.log_warning(f"BUTTONS_DIFF row {name} missing")
            differences += 1
            continue
        for field, value in old.items():
            other = new.get(field)
            if field == "CustomTypeMapping":
                extra = CARD_KEYS.get(name)
                other = {k: v for k, v in other.items() if k != extra}
            if value != other:
                differences += 1
                if isinstance(value, dict) and isinstance(other, dict):
                    added = sorted(set(other) - set(value))
                    removed = sorted(set(value) - set(other))
                    changed = sorted(k for k in set(value) & set(other) if value[k] != other[k])
                    unreal.log_warning(f"BUTTONS_DIFF {name}.{field} added={added} removed={removed} changed={changed}")
                    for key in added + changed:
                        unreal.log_warning(f"BUTTONS_DIFF   {name}[{key}] NOW {str(other[key])[:200]}")
                else:
                    unreal.log_warning(f"BUTTONS_DIFF {name}.{field} HEAD {str(value)[:300]} NOW {str(other)[:300]}")
    for name in sorted(set(current) - set(head)):
        unreal.log_warning(f"BUTTONS_DIFF new row {name}")
    unreal.log_warning(f"BUTTONS_DIFF done rows={len(head)}/{len(current)} differences={differences}")
finally:
    unreal.EditorAssetLibrary.delete_directory("/Game/_RifleGrenadeTmp")
    unreal.SystemLibrary.quit_editor()

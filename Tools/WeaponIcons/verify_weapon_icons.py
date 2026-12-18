"""Checks that every EWeaponName (except DEFAULT_WEAPON) has its own icon in WeaponUI_Data: a row whose SlateBrushAsset
exists, is not SB_DEFAULT, and draws a texture. Run headless (-nullrhi): "-ExecCmds=py <copy of this file>".
Weapon names come from Saved/WeaponIcons/weapon_names.txt (EWeaponName in WeaponSystems.h, one per line).
Writes Saved/WeaponIcons/verify.json and logs WEAPON_ICON_VERIFY lines, then quits.
"""
import json

import unreal

TABLE = "/Game/RTS_Survival/Blueprints/GameUI/WeaponUI/WeaponUI_Data"
OUT = "D:/UE5Projects/RTS_Survival/Saved/WeaponIcons/verify.json"
SKIPPED_WEAPONS = ("DEFAULT_WEAPON",)


def brush_problem(reference):
    if not reference or reference == "None":
        return "no brush"
    if "SB_DEFAULT" in reference:
        return "default brush"
    path = reference.split("'")[1] if "'" in reference else reference
    brush_asset = unreal.load_asset(path)
    if brush_asset is None:
        return "brush asset missing: " + path
    texture = brush_asset.get_editor_property("brush").get_editor_property("resource_object")
    if texture is None:
        return "brush draws nothing"
    return None


def main():
    table = unreal.load_asset(TABLE)
    rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    column = [key for key in rows[0] if key != "Name"][0]
    by_name = {row["Name"]: row.get(column) for row in rows}
    with open("D:/UE5Projects/RTS_Survival/Saved/WeaponIcons/weapon_names.txt") as handle:
        weapons = [line.strip() for line in handle if line.strip()]
    problems = {}
    for weapon in weapons:
        if weapon in SKIPPED_WEAPONS:
            continue
        problem = "no row" if weapon not in by_name else brush_problem(by_name[weapon])
        if problem:
            problems[weapon] = problem
    with open(OUT, "w") as handle:
        json.dump({"weapons": len(weapons), "rows": len(rows), "problems": problems}, handle, indent=1)
    unreal.log("WEAPON_ICON_VERIFY weapons %d rows %d problems %d %s" % (len(weapons), len(rows), len(problems),
                                                                          problems))


try:
    main()
finally:
    unreal.SystemLibrary.quit_editor()

import json
import unreal

TABLE = "/Game/RTS_Survival/Blueprints/GameUI/WeaponUI/WeaponUI_Data"
OUT = "D:/UE5Projects/RTS_Survival/Saved/WeaponIcons/weapon_ui_table.json"


def main():
    table = unreal.load_asset(TABLE)
    names = [str(n) for n in unreal.DataTableFunctionLibrary.get_data_table_row_names(table)]
    columns = unreal.DataTableFunctionLibrary.get_data_table_column_names(table)
    rows = {}
    for column in columns:
        values = unreal.DataTableFunctionLibrary.get_data_table_column_as_string(table, column)
        for name, value in zip(names, values):
            rows.setdefault(name, {})[str(column)] = value
    with open(OUT, "w") as handle:
        json.dump({"columns": [str(c) for c in columns], "rows": rows}, handle, indent=1)
    unreal.log("WEAPON_UI_DUMP rows %d columns %s" % (len(names), [str(c) for c in columns]))


main()
unreal.SystemLibrary.quit_editor()

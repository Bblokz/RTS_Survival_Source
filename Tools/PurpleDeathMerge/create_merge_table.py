"""Create DT_PDMerge from the M1 source CSV. Run after building the reflected row in the editor."""

import csv
from pathlib import Path


ASSET_NAME = "DT_PDMerge"
PACKAGE_PATH = "/Game/RTS_Survival/Units/PurpleDeath/Merge"
ASSET_PATH = f"{PACKAGE_PATH}/{ASSET_NAME}"
ROW_TYPE = "/Script/RTS_Survival.PDMergeRow"
CSV_PATH = Path(__file__).resolve().parent / "catalog" / "PDMerge.csv"


def main():
    import unreal

    if unreal.EditorAssetLibrary.does_asset_exist(ASSET_PATH):
        raise RuntimeError(f"{ASSET_PATH} already exists. This script only makes the initial table.")

    source = CSV_PATH.read_text(encoding="utf-8")
    keys = [row["Name"] for row in csv.DictReader(source.splitlines())]
    if not keys or len(keys) != len(set(keys)):
        raise RuntimeError(f"Missing or duplicate row keys in {CSV_PATH}.")

    row_struct = unreal.load_object(None, ROW_TYPE)
    if row_struct is None:
        raise RuntimeError(f"Build the reflected row before importing {ROW_TYPE}.")

    factory = unreal.DataTableFactory()
    factory.struct = row_struct
    table = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        ASSET_NAME, PACKAGE_PATH, unreal.DataTable, factory
    )
    if table is None:
        raise RuntimeError(f"Could not create {ASSET_PATH}.")

    library = unreal.DataTableFunctionLibrary
    if not library.fill_data_table_from_csv_string(table, source):
        raise RuntimeError(f"Could not fill {ASSET_PATH} from {CSV_PATH}.")
    actual = {str(key) for key in library.get_data_table_row_names(table)}
    if actual != set(keys):
        raise RuntimeError(f"{ASSET_PATH} row keys differ from {CSV_PATH}.")
    if not unreal.EditorAssetLibrary.save_loaded_asset(table):
        raise RuntimeError(f"Could not save {ASSET_PATH}.")
    unreal.log(f"Created {ASSET_PATH} from {CSV_PATH.name}.")


if __name__ == "__main__":
    main()


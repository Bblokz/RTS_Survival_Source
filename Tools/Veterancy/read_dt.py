import unreal
dt = unreal.load_asset("/Game/RTS_Survival/Blueprints/GameUI/ActionUI/Data/VeterancyData/DT_VeterancyIcons")
open("D:/UE5Projects/RTS_Survival/Saved/VeterancyIconsDT.json", "w", encoding="utf-8").write(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(dt))

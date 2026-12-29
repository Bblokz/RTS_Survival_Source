"""Control for sp_compile.sh: makes one material with an open input like the fault of 26 December, in Tests/Models. sp_compile.sh must report it.   SP_BROKEN=remove deletes it again."""
import os

import unreal

FOLDER = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Tests/Models"
NAME = "M_PD_SpineBroken"
mel, eal = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
if os.environ.get("SP_BROKEN") == "remove":
    print("SP removed", eal.delete_asset(FOLDER + "/" + NAME))
else:
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    call = mel.create_material_expression(m, unreal.MaterialExpressionMaterialFunctionCall, -300, 0)
    call.set_material_function(unreal.load_asset("/Game/RTS_Survival/Environment/PurpleDeathGrowth/Materials/Functions/MF_PD_SpineTurn"))
    mel.connect_material_property(call, "Normal", unreal.MaterialProperty.MP_NORMAL)
    mel.recompile_material(m)
    print("SP saved", eal.save_asset(FOLDER + "/" + NAME, False))
print("SP_DONE")

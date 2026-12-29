"""Reads photo textures of the project and writes them as PNG to V:/RR_Velbert/decoy/src. Changes no asset."""
import os
import unreal
OUT = "V:/RR_Velbert/decoy/src/"
LIST = """/Game/MilitaryAirport/Textures/Tileable/T_Planks_BC
/Game/MilitaryAirport/Textures/Tileable/T_Planks_BC_2
/Game/MilitaryAirport/Textures/Tileable/T_Planks_N
/Game/MilitaryAirport/Textures/Tileable/T_Planks_DRO
/Game/MilitaryAirport/Textures/Tileable/T_HelideckFelt_BC
/Game/MilitaryAirport/Textures/Tileable/T_HelideckFelt_N
/Game/MilitaryAirport/Textures/Tileable/T_HelideckFelt_DRO
/Game/MilitaryAirport/Textures/Tileable/T_CorrugatedPanel_BC
/Game/MilitaryAirport/Textures/Tileable/T_CorrugatedPanel_N
/Game/MilitaryAirport/Textures/Tileable/T_CorrugatedPanel_DRO
/Game/Bunkers/Textures/T_wood_bc
/Game/Bunkers/Textures/T_wood_n
/Game/LowPolyForest/Textures/T_Wood_Planks_02
/Game/LowPolyForest/Textures/T_Wooden_Planks_01
/Game/MilitaryBaseCamp/Textures/FloorPlanks/T_floorplank_BaseColor
/Game/MilitaryBaseCamp/Textures/FloorPlanks/T_floorplank_Normal
/Game/Greek_island/Textures/T_fabric/T_fabric_D
/Game/Greek_island/Textures/T_fabric/T_fabric_N
/Game/Greek_island/Textures/T_wood/T_wood_D
/Game/Greek_island/Textures/T_wood/T_wood_02_D
/Game/IndustrialArea/Textures/T_Plain_Rust_A
/Game/IndustrialArea/Textures/T_Plain_Rust_N
/Game/Megascans/Surfaces/Rusty_Painted_Metal_Sheet_vckjca2/T_Rusty_Painted_Metal_Sheet_vckjca2_2K_D
/Game/Megascans/Surfaces/Rusty_Painted_Metal_Sheet_xhtnbhlg/T_Rusty_Painted_Metal_Sheet_xhtnbhlg_2K_D
/Game/Megascans/Surfaces/Burnt_Wall_tmcmadmew/T_Burnt_Wall_tmcmadmew_1K_D
/Game/Megascans/Surfaces/Rusty_Metal_vmghfhro/T_Rusty_Metal_vmghfhro_4K_D
/Game/IndustrialArea/Textures/T_Metall_Barrel_Red_A
/Game/Greek_island/Textures/T_treebark_01/T_treebark_D""".split()
# more cloth and tar in the project, found by name
reg = unreal.AssetRegistryHelpers.get_asset_registry()
for a in reg.get_assets_by_class(unreal.TopLevelAssetPath("/Script/Engine", "Texture2D")):
    n = str(a.asset_name).lower()
    p = str(a.package_name)
    if any(w in n for w in ("tent", "tarp", "canvas", "burlap", "asphalt", "bitum", "rolledroof")) and not any(w in n for w in ("content", "potent", "extent")):
        unreal.log("SRC found " + p)
for path in LIST:
    t = unreal.load_asset(path)
    if t is None:
        unreal.log("SRC missing " + path)
        continue
    task = unreal.AssetExportTask()
    task.object, task.filename = t, OUT + path.split("/")[-1] + ".png"
    task.automated, task.replace_identical, task.prompt = True, True, False
    task.exporter = unreal.TextureExporterPNG()
    ok = unreal.Exporter.run_asset_export_task(task)
    unreal.log("SRC %s %s %dx%d" % ("ok" if ok and os.path.exists(task.filename) else "FAILED", path, t.blueprint_get_size_x(), t.blueprint_get_size_y()))

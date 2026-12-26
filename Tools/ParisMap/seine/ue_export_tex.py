"""Exports project textures to Saved/Paris/seine/texsrc as source pictures for the Seine texture sheets (read-only)."""
import unreal
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/seine/texsrc/"
CF = "/Game/Medieval_Environment/Medieval_Castle_Vol1/Textures/"
MS = "/Game/Megascans/Surfaces/"
L = [CF + "T_CF_01_Stone_Wall_01_BC", CF + "T_CF_01_FlagStone_01_BC",
     "/Game/MilitaryAirport/Textures/Tileable/T_Planks_BC", "/Game/MilitaryAirport/Textures/Tileable/T_Pavement_BC",
     "/Game/RTS_Survival/Materials/ground/Landscape/Berlin/Textures/T_Berlin_BerlinCobble_D",
     MS + "Rusty_Painted_Metal_Sheet_vckjca2/T_Rusty_Painted_Metal_Sheet_vckjca2_2K_D",
     MS + "Rusty_Painted_Metal_Sheet_xhtnbhlg/T_Rusty_Painted_Metal_Sheet_xhtnbhlg_2K_D",
     MS + "Rusty_Metal_vmghfhro/T_Rusty_Metal_vmghfhro_4K_D", MS + "Mud_Stain_wbhscijv/T_Mud_Stain_wbhscijv_4K_D",
     "/Game/IndustrialArea/Textures/T_Asphalt_A", "/Game/MilitaryBaseCamp/Textures/FloorPlanks/T_floorplank_BaseColor"]
for p in L:
    t = unreal.load_asset(p) if unreal.EditorAssetLibrary.does_asset_exist(p) else None
    if t is None:
        unreal.log_warning("SEINETEX missing " + p); continue
    k = unreal.AssetExportTask()
    k.object = t; k.filename = OUT + p.split("/")[-1] + ".tga"; k.automated = True; k.prompt = False; k.replace_identical = True
    k.exporter = unreal.TextureExporterTGA()
    ok = unreal.Exporter.run_asset_export_task(k)
    unreal.log_warning("SEINETEX %s %s %dx%d" % (ok, p.split("/")[-1], t.blueprint_get_size_x(), t.blueprint_get_size_y()))
m = unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/Berlin/BreweryEnclave/Materials/M_BerlinBrewery_Glaze")
unreal.log_warning("SEINETEX glaze %s ism=%s spline=%s" % (m, m and m.get_editor_property("used_with_instanced_static_meshes"), m and m.get_editor_property("used_with_spline_meshes")))

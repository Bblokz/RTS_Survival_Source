"""Author DA_WorldBuilderCatalog in the Unreal editor. Call audit() to inspect or build() to replace its contents.

IDs are part of saved maps. Keep them stable even when renaming a display label or moving a Blueprint.
"""
import re
import sys
from collections import Counter

import unreal

TOOLS = "D:/UE5Projects/RTS_WorldBuilder/Source/Tools/WorldBuilder"
if TOOLS not in sys.path:
    sys.path.insert(0, TOOLS)
import wb_catalog_doodads
import wb_catalog_facts
import wb_catalog_units


ROOT = "/Game/RTS_Survival/WorldBuilder"
CATALOG = "DA_WorldBuilderCatalog"
ENV = "/Game/RTS_Survival/Blueprints/Environment/"
RES = "/Game/RTS_Survival/Blueprints/Resources/ChildBps/"
DEST = ENV + "DestructableEnvActor/"
CAP = ENV + "CaptureObjects/"
BXP = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/"
SPAWNER = "/Game/RTS_Survival/Blueprints/Player/RTS_BP_RTSAsyncSpawner"
WEAPON_PICTURES = "/Game/RTS_Survival/Blueprints/GameUI/WeaponUI/WeaponIcons/Rendered/SB_WeaponUI_"
UNIT_PICTURES = "/Game/RTS_Survival/Textures/GameUI/UnitIcons/Ger/"
UNIT_MODELS = "D:/UE5Projects/RTS_WorldBuilder/Saved/WorldBuilder/unit_models.txt"
CAT = unreal.WorldBuilderCategory

# Keys match wb_template_maps.THEMES and each template's layer info names without _LayerInfo.
LANDSCAPES = {
    "Desert": (
        "Desert", "Build across open sand with dark rock ridges, patches of weeds and scorched concrete.",
        {
            "Sand": "Sand", "DesertGravel": "Desert gravel", "DesertRockDark": "Dark rock",
            "ScorchSandyStone": "Scorched sandstone", "Weedy": "Weeds", "ScorchConcrete": "Scorched concrete",
        },
    ),
    "Highlands": (
        "Highlands", "Carve mountain passes through grassy slopes, rusty soil and loose slate.",
        {
            "GrassCastle": "Grass", "Desert": "Desert soil", "RockDesert": "Desert rock",
            "GraySand": "Yellow sand", "RTSSand": "Red sand", "MountainTop": "Summit rock",
            "Asphalt": "Asphalt", "DarkEarth": "Dark earth", "IronOxide": "Iron oxide",
            "Ochre": "Ochre", "SlateScree": "Slate scree",
        },
    ),
    "RuinedCity": (
        "Ruined city", "Lay cobbled streets through rubble, broken glass and ash under a grey sky.",
        {
            "BerlinRubble": "Rubble", "BerlinAsh": "Ash", "BerlinCobble": "Cobblestones",
            "BerlinGlass": "Broken glass", "BerlinScrub": "Scrub", "BerlinMud": "Mud",
        },
    ),
    "Winter": (
        "Winter", "Cover the battlefield in snow and frost with exposed granite and patches of heath.",
        {
            "FLSnow": "Snow", "FLFrost": "Frost", "FLMoss": "Moss", "FLLichen": "Lichen",
            "FLHeath": "Heath", "FLPeat": "Peat", "FLGranite": "Granite", "FLGravel": "Gravel",
            "FLBurnt": "Burnt ground",
        },
    ),
    "Marshland": (
        "Marshland", "Wind muddy paths between mossy banks, peat beds and algae-covered ground.",
        {
            "PripGrass": "Grass", "PripPeat": "Peat", "PripMoss": "Moss", "PripMud": "Mud",
            "PripSand": "Sand", "PripGravel": "Gravel", "PripEarth": "Earth",
            "PripAsh": "Ash", "PripAlgae": "Algae",
        },
    ),
}

# Stable ID, palette label, category, Blueprint package, flags (s scatter, a align to slope, f fixed size).
ENTRIES = [
    # Resources
    ("radixite_crystal", "Radixite crystal", CAT.RESOURCES, RES + "Radixite/Resource_Radixite_Crystal", "f"),
    ("radixite_crystal_large", "Large radixite crystal", CAT.RESOURCES, RES + "Radixite/Resource_Radixite_Crystal_Large", "f"),
    ("radixite_crystal_spire", "Radixite spire", CAT.RESOURCES, RES + "Radixite/Resource_Radixite_Crystal_LargePoint", "f"),
    ("radixite_crystal_growing", "Growing radixite crystal", CAT.RESOURCES, RES + "Radixite/Resource_Radixite_Crystal_LargeWithGrowth", "f"),
    ("radixite_crystal_fast", "Fast radixite crystal", CAT.RESOURCES, RES + "Radixite/Resource_Radixite_Crystal_LargeWithGrowthFast", "f"),
    ("radixite_crater", "Radixite crater", CAT.RESOURCES, RES + "Radixite/Resource_Radixite_Crater0", "f"),
    ("radixite_pool_boiling", "Boiling radixite pool", CAT.RESOURCES, ENV + "RadixitePools/BP_RadixitePool_Siedetopf", "f"),
    ("radixite_pool_fissure", "Radixite fissure", CAT.RESOURCES, ENV + "RadixitePools/BP_RadixitePool_Spaltquelle", "f"),
    ("radixite_pool_chain", "Chain of radixite pools", CAT.RESOURCES, ENV + "RadixitePools/BP_RadixitePool_Trichterkette", "f"),
    ("metal_red", "Red metal deposit", CAT.RESOURCES, RES + "Metal/OreMountains/Resource_Metal_Ore_Blutbarren", "f"),
    ("metal_yellow", "Yellow metal deposit", CAT.RESOURCES, RES + "Metal/OreMountains/Resource_Metal_Ore_Gelbguss", "f"),
    ("metal_hematite", "Hematite deposit", CAT.RESOURCES, RES + "Metal/OreMountains/Resource_Metal_Ore_Glaskopf", "f"),
    ("metal_hematite_small", "Small hematite deposit", CAT.RESOURCES, RES + "Metal/OreMountains/Resource_Metal_Ore_Glaskopf_Small", "f"),
    ("metal_hematite_tiny", "Tiny hematite deposit", CAT.RESOURCES, RES + "Metal/OreMountains/Resource_Metal_Ore_Glaskopf_Smaller", "f"),
    ("metal_pyrite", "Pyrite deposit", CAT.RESOURCES, RES + "Metal/OreMountains/Resource_Metal_Ore_Katzengold", "f"),
    ("metal_pyrite_small", "Small pyrite deposit", CAT.RESOURCES, RES + "Metal/OreMountains/Resource_Metal_Ore_Katzengold_Small", "f"),
    ("metal_pyrite_tiny", "Tiny pyrite deposit", CAT.RESOURCES, RES + "Metal/OreMountains/Resource_Metal_Ore_Katzengold_Smaller", "f"),
    ("metal_barrels", "Scrap barrels", CAT.RESOURCES, RES + "Metal/Resource_Metal_Barrels", "f"),
    ("metal_water_tank", "Broken water tank", CAT.RESOURCES, RES + "Metal/Resource_Metal_BrokenWaterTank", "f"),
    ("metal_rails", "Scrap rails", CAT.RESOURCES, RES + "Metal/Resource_Metal_Rails", "f"),
    ("metal_ruin", "Scrap metal ruin", CAT.RESOURCES, RES + "Metal/Resource_Metal_Ruin1", "f"),
    ("metal_tower", "Scrap metal tower", CAT.RESOURCES, RES + "Metal/Resource_MetalTower", "f"),

    # Capture points
    ("supply_crane", "Supply crane", CAT.CAPTURE_POINTS, ENV + "SupplyPoint/BP_SupplyPoint_TowerCrane", "f"),
    ("lookout_tower", "Lookout tower", CAT.CAPTURE_POINTS, ENV + "OreMountains/LookoutTowers/BP_OreLookoutTower", "f"),
    ("capture_bunker_37mm", "37 mm gun bunker", CAT.CAPTURE_POINTS, CAP + "Bunkers/BP_CaptureBunker_37MM", "f"),
    ("capture_bunker_turret", "Turret bunker", CAT.CAPTURE_POINTS, CAP + "Bunkers/BP_CaptureBunker_Turret", "f"),
    ("capture_bunker_flak88", "Flak 88 bunker", CAT.CAPTURE_POINTS, CAP + "GerBunkers/BP_CaptureGerBunker_Flak88", "f"),
    ("capture_bunker_quad", "Quad flak bunker", CAT.CAPTURE_POINTS, CAP + "GerBunkers/BP_CaptureGerBunker_Flakvierling", "f"),
    ("pit_flak37", "Flak 37 pit", CAT.CAPTURE_POINTS, CAP + "GerPits/BP_CaptureGerPit_Flak37", "f"),
    ("pit_flak88", "Flak 88 pit", CAT.CAPTURE_POINTS, CAP + "GerPits/BP_CaptureGerPit_Flak88", "f"),
    ("pit_lefh18", "Light howitzer pit", CAT.CAPTURE_POINTS, CAP + "GerPits/BP_CaptureGerPit_LeFH18", "f"),
    ("pit_sfh18", "Heavy howitzer pit", CAT.CAPTURE_POINTS, CAP + "GerPits/BP_CaptureGerPit_SFH18", "f"),
    ("pit_mortar", "Mortar pit", CAT.CAPTURE_POINTS, CAP + "GerPits/BP_CaptureGerPit_Mortar", "f"),
    ("pit_pak40", "Pak 40 pit", CAT.CAPTURE_POINTS, CAP + "GerPits/BP_CaptureGerPit_Pak40", "f"),
    ("pit_panzerschreck", "Panzerschreck pit", CAT.CAPTURE_POINTS, CAP + "GerPits/BP_CaptureGerPit_Panzerschreck", "f"),
    ("pit_puppchen", "Puppchen rocket gun pit", CAT.CAPTURE_POINTS, CAP + "GerPits/BP_CaptureGerPit_Puppchen", "f"),
    ("pit_twin_mg42", "Twin MG 42 pit", CAT.CAPTURE_POINTS, CAP + "GerPits/BP_CaptureGerPit_TwinMG42", "f"),
    ("capture_brummbar", "Brummbär assault tank", CAT.CAPTURE_POINTS, CAP + "Vehicles/BP_CaptureBrummbar", "f"),
    ("buried_flak_luchs", "Buried Flak Luchs", CAT.CAPTURE_POINTS, ENV + "OreMountains/BuriedArmour/BP_BuriedArmour_FlakLuchs", "f"),
    ("buried_panzer_iv", "Buried Panzer IV", CAT.CAPTURE_POINTS, ENV + "OreMountains/BuriedArmour/BP_BuriedArmour_PzIV_F1_Assault", "f"),
    ("buried_stug", "Buried StuG III", CAT.CAPTURE_POINTS, ENV + "OreMountains/BuriedArmour/BP_BuriedArmour_StuGIII", "f"),
    ("buried_wespe", "Buried Wespe", CAT.CAPTURE_POINTS, ENV + "OreMountains/BuriedArmour/BP_BuriedArmour_Wespe", "f"),
    ("ore_station", "Ore station", CAT.CAPTURE_POINTS, ENV + "OreMountains/HeapStations/BP_OreHeapStation", "f"),
    ("ore_station_chute", "Ore station with chute", CAT.CAPTURE_POINTS, ENV + "OreMountains/HeapStations/BP_OreHeapStation_Erzrolle", "f"),
    ("buried_mortar_halftrack", "Buried mortar half-track", CAT.CAPTURE_POINTS, ENV + "OreMountains/BuriedArmour/BP_BuriedArmour_Sdkfz251_MortarTW", "f"),

    # Garrisons
    ("garrison_bunker_1", "Infantry bunker 1", CAT.GARRISONS, DEST + "GarrisonableBuildings/Bunkers/BP_Garrison_Bunker_1", "f"),
    ("garrison_bunker_2", "Infantry bunker 2", CAT.GARRISONS, DEST + "GarrisonableBuildings/Bunkers/BP_Garrison_Bunker_2", "f"),
    ("garrison_soviet_bunker", "Soviet infantry bunker", CAT.GARRISONS, DEST + "GarrisonableBuildings/RusBunkers/BP_Garrison_RusBunker_1", "f"),
    ("garrison_five_storey", "Five-storey block", CAT.GARRISONS, DEST + "GarrisonableBuildings/5Story/Garrison_PostApo_5Story", "f"),
    ("garrison_five_storey_tall", "Tall five-storey block", CAT.GARRISONS, DEST + "GarrisonableBuildings/5Story/Garrison_PostApo_5StoryHigh", "f"),
    ("garrison_six_storey", "Six-storey block", CAT.GARRISONS, DEST + "GarrisonableBuildings/6Story/Garrison_PostApo_6Story", "f"),
    ("garrison_unfinished", "Unfinished house", CAT.GARRISONS, DEST + "GarrisonableBuildings/Forgotten/Garrison_Forgotten_Construction", "f"),
    ("garrison_tower_1", "Ruined tower block 1", CAT.GARRISONS, DEST + "GarrisonableBuildings/PostApoNuclear/Garrison_PostApo_HighriseLarge1", "f"),
    ("garrison_tower_2", "Ruined tower block 2", CAT.GARRISONS, DEST + "GarrisonableBuildings/PostApoNuclear/Garrison_PostApo_HighriseLarge2", "f"),
    ("garrison_long", "Long apartment block", CAT.GARRISONS, DEST + "GarrisonableBuildings/PostApoNuclear/Garrison_PostApo_LargeHorizontal", "f"),

    # Buildings
    ("log_house_1", "Log house 1", CAT.BUILDINGS, ENV + "Prypyat/Village/Blueprints/BP_PolesieLogHouse_A", ""),
    ("log_house_2", "Log house 2", CAT.BUILDINGS, ENV + "Prypyat/Village/Blueprints/BP_PolesieLogHouse_B", ""),
    ("house", "Abandoned house", CAT.BUILDINGS, DEST + "PostApo/BP_Dest_PostApo_House", ""),
    ("high_rise_1", "High-rise 1", CAT.BUILDINGS, DEST + "PostApo/BP_Dest_PostApo_HighRise1", ""),
    ("high_rise_2", "High-rise 2", CAT.BUILDINGS, DEST + "PostApo/BP_Dest_PostApo_HighRise2", ""),
    ("building_site", "Construction site", CAT.BUILDINGS, DEST + "PostApo/BP_Dest_PostApo_Construction", ""),
    ("airfield_building", "Airfield building", CAT.BUILDINGS, DEST + "Airport/BP_Airport_Dest_Building01", ""),
    ("brewery_hall", "Brewery hall", CAT.BUILDINGS, ENV + "Berlin/BreweryEnclave/Blueprints/BP_Berlin_BreweryHall", ""),
    ("brewery_vaults", "Brewery vaults", CAT.BUILDINGS, ENV + "Berlin/BreweryEnclave/Blueprints/BP_Berlin_BreweryVaults", ""),
    ("church_nave", "Church nave", CAT.BUILDINGS, ENV + "Berlin/Church/BP_Church_Nave", ""),
    ("church_tower", "Church tower", CAT.BUILDINGS, ENV + "Berlin/Church/BP_Church_Tower", ""),
    ("chapel", "Cemetery chapel", CAT.BUILDINGS, ENV + "Berlin/Cemetery/BP_CMT_10_Chapel", ""),
    ("mausoleum", "Gabled mausoleum", CAT.BUILDINGS, ENV + "Berlin/Cemetery/BP_CMT_07_MausoleumGable", ""),
    ("mausoleum_flat", "Flat-roofed mausoleum", CAT.BUILDINGS, ENV + "Berlin/Cemetery/BP_CMT_08_MausoleumFlat", ""),
    ("victory_column", "Victory column", CAT.BUILDINGS, ENV + "Berlin/Boulevard/BP_BLV_VictoryColumn", ""),
    ("partisan_memorial", "Partisan memorial", CAT.BUILDINGS, ENV + "Prypyat/Memorial/Blueprints/BP_PolesiePartisanMemorial", ""),
    ("sanded_house_1", "House in the sand 1", CAT.BUILDINGS, ENV + "Desert/SandedHouses/BP_SandedHouse_Mauergarten", ""),
    ("sanded_house_2", "House in the sand 2", CAT.BUILDINGS, ENV + "Desert/SandedHouses/BP_SandedHouse_Sattelbruch", ""),
    ("sanded_house_3", "House in the sand 3", CAT.BUILDINGS, ENV + "Desert/SandedHouses/BP_SandedHouse_Wehe", ""),

    # Ruins
    ("facade_low", "Single-storey facade", CAT.RUINS, ENV + "Berlin/RuinKit/Blueprints/BP_BerlinRuin_B1_Facade1St_B", ""),
    ("facade_medium", "Two-storey facade", CAT.RUINS, ENV + "Berlin/RuinKit/Blueprints/BP_BerlinRuin_B2_Facade2St_A", ""),
    ("facade_high", "Four-storey facade", CAT.RUINS, ENV + "Berlin/RuinKit/Blueprints/BP_BerlinRuin_B3_Facade4St", ""),
    ("firewall", "Exposed firewall", CAT.RUINS, ENV + "Berlin/RuinKit/Blueprints/BP_BerlinRuin_B4_Firewall", ""),
    ("facade_corner", "Ruined street corner", CAT.RUINS, ENV + "Berlin/RuinKit/Blueprints/BP_BerlinRuin_B5_CornerL", ""),
    ("wall_stub", "Broken wall stump", CAT.RUINS, ENV + "Berlin/RuinKit/Blueprints/BP_BerlinRuin_B6_Stub_B", ""),
    ("debris_bed", "Rubble bed", CAT.RUINS, ENV + "Berlin/RuinKit/Blueprints/BP_BerlinRuin_B8_DebrisBed", ""),
    ("corner_tower", "Ruined corner tower", CAT.RUINS, ENV + "Berlin/RuinKit/Blueprints/BP_BerlinRuin_E1_CornerTower", ""),
    ("courtyard", "Ruined courtyard", CAT.RUINS, ENV + "Berlin/RuinKit/Blueprints/BP_BerlinRuin_E2_Courtyard", ""),
    ("row_houses", "Burned-out row houses", CAT.RUINS, ENV + "Berlin/RuinKit/Blueprints/BP_BerlinRuin_E3_CoreRow", ""),
    ("ruin_ring", "Ring of broken walls", CAT.RUINS, ENV + "Berlin/RuinKit/Blueprints/BP_BerlinRuin_E4_StubRing_A", ""),
    ("house_shell", "Hollowed-out house", CAT.RUINS, ENV + "Berlin/RuinKit/Blueprints/BP_BerlinRuin_E5_Shell1St_A", ""),
    ("half_house_1", "Collapsed brick house 1", CAT.RUINS, ENV + "Berlin/RuinKit/Blueprints/BP_BerlinRuin_E7_HalfHouse_A", ""),
    ("half_house_2", "Collapsed brick house 2", CAT.RUINS, ENV + "Berlin/RuinKit/Blueprints/BP_BerlinRuin_E7_HalfHouse_B", ""),
    ("garden_arch", "Ruined garden arch", CAT.RUINS, ENV + "Berlin/RuinKit/Blueprints/BP_BerlinRuin_G1_GardenArch", ""),
    ("rubble_corner", "Broken masonry corner", CAT.RUINS, ENV + "Berlin/RuinKit/Cover/BP_BerlinCover_02_CornerL", ""),
    ("fallen_slab", "Toppled slab", CAT.RUINS, ENV + "Berlin/RuinKit/Cover/BP_BerlinCover_04_ToppledSlab", ""),
    ("fallen_chimney", "Fallen chimney", CAT.RUINS, ENV + "Berlin/RuinKit/Cover/BP_BerlinCover_05_FallenChimney", ""),
    ("ruined_doorway", "Ruined doorway", CAT.RUINS, ENV + "Berlin/RuinKit/Cover/BP_BerlinCover_07_Doorway", ""),
    ("cellar_edge", "Exposed cellar", CAT.RUINS, ENV + "Berlin/RuinKit/Cover/BP_BerlinCover_09_CellarLip", ""),
    ("masonry_block", "Masonry block", CAT.RUINS, ENV + "Berlin/RuinKit/Cover/BP_BerlinCover_10_MasonryBlock", ""),
    ("brick_heap", "Brick pile", CAT.RUINS, ENV + "Berlin/RuinKit/Cover/BP_BerlinCoverHeap_Brick", "sa"),
    ("collapse_large", "Large rubble heap", CAT.RUINS, ENV + "Berlin/RuinKit/Cover/BP_BerlinCoverHeap_Collapse_L", ""),
    ("collapse_small", "Small rubble heap", CAT.RUINS, ENV + "Berlin/RuinKit/Cover/BP_BerlinCoverHeap_Collapse_S", "sa"),
    ("concrete_heap", "Concrete rubble", CAT.RUINS, ENV + "Berlin/RuinKit/Cover/BP_BerlinCoverHeap_Concrete_A", "sa"),
    ("mausoleum_ruin", "Ruined mausoleum", CAT.RUINS, ENV + "Berlin/Cemetery/BP_CMT_09_MausoleumRuin", ""),
    ("cathedral_arch", "Fallen cathedral arch", CAT.RUINS, ENV + "Berlin/Dom/R6/BP_DomCover_Arch_A", ""),
    ("cathedral_pinnacle", "Fallen stone spire", CAT.RUINS, ENV + "Berlin/Dom/R6/BP_DomCover_Pinnacle_A", ""),
    ("cathedral_window", "Broken stone window", CAT.RUINS, ENV + "Berlin/Dom/R6/BP_DomCover_Window_A", ""),
    ("brandenburg_gate", "Ruined Brandenburg Gate", CAT.RUINS, ENV + "Landmarks/BrandenburgGate/BP_BrandenburgGateRuin", ""),
    ("sanded_frame", "Buried house frame", CAT.RUINS, ENV + "Desert/SandedHouses/BP_SandedHouse_Gerippe", ""),
    ("sanded_cactus", "Buried cactus house", CAT.RUINS, ENV + "Desert/SandedHouses/BP_SandedHouse_Kakteenhaus", ""),
    ("sanded_leaning", "Leaning desert house", CAT.RUINS, ENV + "Desert/SandedHouses/BP_SandedHouse_Schieflage", ""),
    ("cathedral_column_1", "Cathedral column 1", CAT.RUINS, ENV + "Berlin/Dom/Pillars/BP_DomColumn_A", ""),
    ("cathedral_column_2", "Cathedral column 2", CAT.RUINS, ENV + "Berlin/Dom/Pillars/BP_DomColumn_B", ""),
    ("cathedral_statue_1", "Cathedral statue 1", CAT.RUINS, ENV + "Berlin/Dom/R5/BP_DomStatue_A", ""),
    ("cathedral_statue_2", "Cathedral statue 2", CAT.RUINS, ENV + "Berlin/Dom/R5/BP_DomStatue_D", ""),
    ("cathedral_gable", "Fallen gable", CAT.RUINS, ENV + "Berlin/Dom/R6/BP_DomBlock_Gable_A", ""),
    ("cathedral_vault", "Fallen vault", CAT.RUINS, ENV + "Berlin/Dom/R6/BP_DomBlock_Vault_A", ""),
    ("cathedral_blocks", "Cathedral blocks", CAT.RUINS, ENV + "Berlin/Dom/R6/BP_DomCover_Blocks_A", ""),
    ("ruin_low_wall", "Ruined wall run", CAT.RUINS, ENV + "Berlin/RuinKit/Cover/BP_BerlinCover_01_WallRun", ""),
    ("ruin_facade_panels", "Fallen facade panels", CAT.RUINS, ENV + "Berlin/RuinKit/Cover/BP_BerlinCover_08_FacadePanels", ""),

    # Industrial
    ("shipping_container", "Shipping container", CAT.INDUSTRIAL, DEST + "Industrial/BP_Industrial_Dest_Container", ""),
    ("freight_container", "Weathered freight container", CAT.INDUSTRIAL, DEST + "PostApo/BP_Dest_PostApo_Container", ""),
    ("industrial_hangar", "Industrial hangar", CAT.INDUSTRIAL, DEST + "Industrial/BP_Industrial_Dest_Hangar", ""),
    ("old_hangar", "Abandoned hangar", CAT.INDUSTRIAL, DEST + "PostApo/BP_Dest_PostApo_Hangar1", ""),
    ("oil_tank_1", "Oil tank 1", CAT.INDUSTRIAL, DEST + "Industrial/BP_Industrial_Dest_OilTank1", ""),
    ("oil_tank_2", "Oil tank 2", CAT.INDUSTRIAL, DEST + "Industrial/BP_Industrial_Dest_OilTank2", ""),
    ("oil_tank_barrels", "Oil tank with barrels", CAT.INDUSTRIAL, DEST + "Industrial/BP_Industrial_Dest_OilTankBarrels1", ""),
    ("fuel_silo", "Fuel silo", CAT.INDUSTRIAL, DEST + "PostApo/BP_Dest_PostApo_FuelSilo", ""),
    ("storage_silo", "Storage silo", CAT.INDUSTRIAL, DEST + "PostApo/BP_Dest_PostApo_Silo", ""),
    ("water_tank", "Water tank", CAT.INDUSTRIAL, DEST + "PostApo/BP_Dest_PostApo_WaterTank", ""),
    ("water_tower", "Water tower", CAT.INDUSTRIAL, DEST + "PostApo/BP_Dest_PostApo_WaterTower", ""),
    ("smokestack", "Smokestack", CAT.INDUSTRIAL, DEST + "PostApo/BP_Dest_PostApo_Chimney", ""),
    ("broken_stack", "Broken smokestack", CAT.INDUSTRIAL, DEST + "PostApo/BP_Dest_PostApo_DestroyedChimney", ""),
    ("gantry_crane", "Gantry crane", CAT.INDUSTRIAL, DEST + "Industrial/Crane/BP_Dest_4LeggedIndustrial_Crane", ""),
    ("yard_crane", "Yard crane", CAT.INDUSTRIAL, DEST + "PostApo/BP_Dest_PostApo_Crane", ""),
    ("damaged_crane", "Damaged crane", CAT.INDUSTRIAL, DEST + "PostApo/BP_Dest_PostApo_Crane2_Damaged", ""),
    ("soviet_crane", "Soviet crane", CAT.INDUSTRIAL, DEST + "Soviet/BP_Dest_SovietCrane_1", ""),
    ("steel_tower", "Broken steel tower", CAT.INDUSTRIAL, DEST + "Industrial/SteelTowers/BP_Dest_SteelTower_009", ""),
    ("transmission_tower", "Transmission tower", CAT.INDUSTRIAL, DEST + "Industrial/Electricity/BP_Electricity_TransmissionLIne", ""),
    ("power_pole", "Power pole", CAT.INDUSTRIAL, DEST + "Industrial/Electricity/BP_Electricity_SinglePole1", ""),
    ("power_station_block_1", "Power station 1", CAT.INDUSTRIAL, DEST + "PostApo/BP_Dest_PostApo_PwrStation5", ""),
    ("power_station_block_2", "Power station 2", CAT.INDUSTRIAL, DEST + "PostApo/BP_Dest_PostApo_PwrStation7", ""),
    ("nuclear_plant", "Ruined nuclear plant", CAT.INDUSTRIAL, DEST + "PostApo/BP_Dest_PostApo_Nuclear", ""),
    ("engine", "Industrial engine", CAT.INDUSTRIAL, DEST + "PostApo/BP_Dest_PostApo_Engine", ""),
    ("gearbox", "Gearbox", CAT.INDUSTRIAL, DEST + "Industrial/GearBoxes/BP_Dest_Industry_Gearbox_1", ""),
    ("rotor", "Turbine rotor", CAT.INDUSTRIAL, DEST + "Industrial/Rotors/BP_Dest_Industry_Rotor", ""),
    ("pipes", "Steel pipes", CAT.INDUSTRIAL, DEST + "Industrial/Pipes/BP_Dest_Crushable_RusPipes1", ""),
    ("drain_pipes", "Drainpipe stack", CAT.INDUSTRIAL, DEST + "Airport/BP_Airport_Dest_DrainPipeStack", ""),
    ("drill_rig", "Drilling rig", CAT.INDUSTRIAL, ENV + "FrozenLake/DrillRig/Blueprints/BP_FL_DrillRig_A_FourLeg", ""),
    ("ore_crusher_house", "Ore crusher", CAT.INDUSTRIAL, ENV + "OreMountains/Sites/BaseA/BP_OreBaseA_CrusherHouse", ""),
    ("ore_silos", "Ore silos", CAT.INDUSTRIAL, ENV + "OreMountains/Sites/BaseA/BP_OreBaseA_SiloGroup", ""),
    ("weighbridge_booth", "Weighbridge booth", CAT.INDUSTRIAL, ENV + "OreMountains/Sites/Weighbridge/BP_OreWB_Booth", ""),
    ("power_station_main", "Main power station", CAT.INDUSTRIAL, DEST + "PostApo/BP_Dest_PostApo_MasterPwrStation1", ""),
    ("container_box", "Container", CAT.INDUSTRIAL, DEST + "PostApo/BP_Dest_PostApo_ContainerBox1", ""),
    ("oil_drum_crane", "Crane with oil drums", CAT.INDUSTRIAL, DEST + "Industrial/Crane/BP_Dest_4LeggedIndustrial_Crane_OilBarrle", ""),
    ("cryo_pump", "Cryo pump", CAT.INDUSTRIAL, ENV + "FrozenLake/CryoPump/Blueprints/BP_FL_CryoPump_B_Intact", ""),
    ("cryo_pump_destroyed", "Destroyed cryo pump", CAT.INDUSTRIAL, ENV + "FrozenLake/CryoPump/Blueprints/BP_FL_CryoPump_B_Destroyed", ""),
    ("steel_tower_2", "Fallen steel tower 1", CAT.INDUSTRIAL, DEST + "Industrial/SteelTowers/BP_Dest_SteelTower_003", ""),
    ("steel_tower_3", "Fallen steel tower 2", CAT.INDUSTRIAL, DEST + "Industrial/SteelTowers/BP_Dest_SteelTower_006", ""),

    # Military
    ("aircraft_hangar", "Aircraft hangar", CAT.MILITARY, DEST + "Airport/BP_Airport_Dest_Hangar", ""),
    ("parked_il2", "Parked Il-2", CAT.MILITARY, ENV + "Berlin/Boulevard/BP_BLV_Il2Parked", ""),
    ("revetment", "Aircraft revetment", CAT.MILITARY, ENV + "Berlin/Boulevard/BP_BLV_Revetment", ""),
    ("field_bunker", "Field bunker", CAT.MILITARY, DEST + "Military/BP_Military_Dest_Bunker05", ""),
    ("camo_net_1", "Camouflage net 1", CAT.MILITARY, DEST + "Military/BP_Military_Dest_Camonet", ""),
    ("camo_net_2", "Camouflage net 2", CAT.MILITARY, DEST + "Military/BP_Military_Dest_Camonet_2", ""),
    ("communication_trench", "Communication trench", CAT.MILITARY, ENV + "RedLine/BP_RL_CommTrench", ""),
    ("dugout", "Dugout", CAT.MILITARY, ENV + "RedLine/BP_RL_Dugout", ""),
    ("gun_bay", "Gun bay", CAT.MILITARY, ENV + "RedLine/BP_RL_GunBay", ""),
    ("mg_nest", "Machine gun nest", CAT.MILITARY, ENV + "RedLine/BP_RL_MGNest", ""),
    ("trench_bend", "Trench bend", CAT.MILITARY, ENV + "RedLine/BP_RL_Trench_Bend", ""),
    ("trench_straight", "Straight trench", CAT.MILITARY, ENV + "RedLine/BP_RL_Trench_Straight", ""),
    ("trench_end", "Trench end", CAT.MILITARY, ENV + "RedLine/BP_RL_TrenchEnd", ""),
    ("destroyed_pillbox", "Destroyed pillbox", CAT.MILITARY, ENV + "RedLine/Pillbox/BP_Obstacle_RL_PillboxDestroyed", ""),
    ("aa_position", "Anti-aircraft emplacement", CAT.MILITARY, ENV + "Prypyat/Airfield/Blueprints/BP_PrypyatRidge_AA_Shell_East", ""),
    ("pit_shell", "Empty gun pit", CAT.MILITARY, ENV + "Prypyat/Airfield/Blueprints/BP_PrypyatRidge_Pit_Shell_East", ""),
    ("nissen_shed", "Nissen hut", CAT.MILITARY, ENV + "OreMountains/Sites/BaseA/BP_OreBaseA_NissenShed", ""),
    ("radio_hut", "Radio hut", CAT.MILITARY, ENV + "OreMountains/Sites/RadioOutpost/BP_OreRadio_Funkbude", ""),
    ("field_hospital", "Field hospital", CAT.MILITARY, ENV + "Berlin/FieldHospital/BP_BerlinFieldHospital", ""),
    ("direction_finder", "Direction finder", CAT.MILITARY, ENV + "OderWarthe/Stations/BP_OW_DFStation", ""),
    ("direction_finder_loop", "Direction finder with loop", CAT.MILITARY, ENV + "OderWarthe/Stations/BP_OW_DFStation_Loop", ""),
    ("jammer", "Radio jammer", CAT.MILITARY, ENV + "OderWarthe/Targets/Blueprints/BP_OW_Target_Jammer", ""),
    ("forge_bunker", "Forge command bunker", CAT.MILITARY, ENV + "Berlin/ForgeStation/BP_ForgeStation_CommandBunker", ""),
    ("forge_rig", "Forge rig", CAT.MILITARY, ENV + "Berlin/ForgeStation/BP_ForgeStation_Rig", ""),
    ("missile_stack_1", "Missile stack 1", CAT.MILITARY, DEST + "Military/MissileStacks/BP_Military_Dest_MissileStack_1", ""),
    ("missile_stack_2", "Missile stack 2", CAT.MILITARY, DEST + "Military/MissileStacks/BP_Military_Dest_MissileStack_3", ""),
    ("sandbag_corner", "Sandbag corner", CAT.MILITARY, ENV + "Prypyat/Airfield/Blueprints/BP_PrypyatSandbags_LReturn", ""),
    ("sandbag_straight", "Straight sandbags", CAT.MILITARY, ENV + "Prypyat/Airfield/Blueprints/BP_PrypyatSandbags_Straight", ""),

    # Farm. Crop fields come with a closed 20 x 15 m rectangle, as do the scrub patches below.
    ("barn", "Barn", CAT.FARM, DEST + "Farm/BP_Farm_Dest_Barn", ""),
    ("farmhouse", "Farmhouse", CAT.FARM, DEST + "Farm/BP_Farm_Dest_FarmHouse", ""),
    ("hay_shed", "Hay shed", CAT.FARM, DEST + "Farm/BP_Farm_Dest_HayShed", ""),
    ("stable", "Stable", CAT.FARM, DEST + "Farm/BP_Farm_Dest_Stable", ""),
    ("sweep_well", "Sweep well", CAT.FARM, ENV + "Prypyat/Village/Blueprints/BP_PolesieSweepWell", ""),
    ("stork_nest", "Stork nest on pole", CAT.FARM, ENV + "Prypyat/Village/Blueprints/BP_PolesieStorkNestPole_A", ""),
    ("tractor_s65", "S-65 tractor", CAT.FARM, DEST + "NaturalCover/Tractors/BP_Cover_Tractor_S65", ""),
    ("tractor_stz1", "STZ-1 tractor", CAT.FARM, DEST + "NaturalCover/Tractors/BP_Cover_Tractor_STZ1", ""),
    ("pumpkin_patch", "Pumpkin patch", CAT.FARM, ENV + "CrushableInstancedActor/FarmCrops/BP_CropField_Pumpkin", ""),
    ("vineyard", "Vineyard", CAT.FARM, ENV + "CrushableInstancedActor/FarmCrops/BP_CropField_Vineyard", ""),
    ("wheat_field", "Wheat field", CAT.FARM, ENV + "CrushableInstancedActor/FarmCrops/BP_CropField_Wheat", ""),
    ("burnt_wheat", "Burnt wheat field", CAT.FARM, ENV + "CrushableInstancedActor/FarmCrops/BP_CropField_WheatBurned", ""),

    # Walls
    ("garden_wall_low", "Low garden wall", CAT.WALLS, ENV + "Berlin/GardenWalls/BP_BerlinGarden_Low_A", ""),
    ("garden_wall_low_long", "Long low garden wall", CAT.WALLS, ENV + "Berlin/GardenWalls/BP_BerlinGarden_LowLong_A", ""),
    ("garden_wall", "Garden wall", CAT.WALLS, ENV + "Berlin/GardenWalls/BP_BerlinGarden_Med_A", ""),
    ("garden_wall_long", "Long garden wall", CAT.WALLS, ENV + "Berlin/GardenWalls/BP_BerlinGarden_MedLong_A", ""),
    ("garden_pier_low", "Low garden pillar", CAT.WALLS, ENV + "Berlin/GardenWalls/BP_BerlinGarden_Pier_Low", ""),
    ("garden_pier", "Garden pillar", CAT.WALLS, ENV + "Berlin/GardenWalls/BP_BerlinGarden_Pier_Med", ""),
    ("cemetery_wall", "Cemetery wall", CAT.WALLS, ENV + "Berlin/Cemetery/BP_CMT_11_GraveWall_A", ""),
    ("cemetery_post", "Cemetery gatepost", CAT.WALLS, ENV + "Berlin/Cemetery/BP_CMT_13_GatePost", ""),
    ("airfield_fence", "Airfield wire fence", CAT.WALLS, DEST + "Airport/BP_Airport_Dest_FenceWire", ""),
    ("wire_fence", "Industrial wire fence", CAT.WALLS, DEST + "Industrial/BP_Industrial_Dest_FenceWire", ""),
    ("factory_wall", "Factory wall", CAT.WALLS, DEST + "Industrial/BP_Industrial_Dest_Wall", ""),
    ("military_fence", "Military concrete fence", CAT.WALLS, DEST + "Military/ConcreteWall/BP_Dest_Military_ConcreteFence_1", ""),
    ("concrete_fence", "Concrete fence", CAT.WALLS, DEST + "Military/ConcreteWall/BP_Dest_PostApo_ConcreteFence", ""),
    ("fence_corner", "Concrete fence corner", CAT.WALLS, DEST + "Military/ConcreteWall/BP_Dest_PostApo_ConcreteFenceCorner", ""),
    ("fence_gate", "Concrete fence gate", CAT.WALLS, DEST + "Military/ConcreteWall/BP_Dest_PostApo_ConcreteFenceGate", ""),
    ("fence_long", "Long concrete fence", CAT.WALLS, DEST + "Military/ConcreteWall/BP_Dest_PostApo_ConcreteFenceLong", ""),
    ("rampart_gate", "Rampart gate", CAT.WALLS, DEST + "Military/WalkableWall/BP_Military_Dest_WalkableGate", ""),
    ("rampart", "Walkable rampart", CAT.WALLS, DEST + "Military/WalkableWall/BP_Military_Dest_WalkableWall_Middle", ""),

    # Obstacles. Pripyat uses the concrete roadblock for teeth. The Oder-Warthe teeth are bare meshes.
    ("barbed_wire", "Barbed wire", CAT.OBSTACLES, DEST + "Military/Barricades/BP_Military_Dest_BarbedWire", "a"),
    ("barbed_wire_long", "Long barbed wire", CAT.OBSTACLES, DEST + "Military/Barricades/BP_Military_Dest_BarbedWireLong", "a"),
    ("hedgehog", "Tank hedgehog", CAT.OBSTACLES, DEST + "Military/Barricades/BP_Military_Dest_Hedgehog", "a"),
    ("hedgehog_group", "Thin tank hedgehog", CAT.OBSTACLES, DEST + "Military/Barricades/BP_Military_Dest_Hedgehog4", "a"),
    ("hedgehog_large", "Large tank hedgehog", CAT.OBSTACLES, DEST + "Military/Barricades/BP_Military_Dest_LargeHedgehog", "a"),
    ("concrete_barrier", "Dragon's teeth barrier", CAT.OBSTACLES, DEST + "Military/Barricades/BP_Military_Dest_ConcreteBarrier", "a"),
    ("mossy_barrier", "Mossy concrete barrier", CAT.OBSTACLES, DEST + "Military/Barricades/BP_Military_Dest_MossyConcreteBarrier", "a"),
    ("pylon", "Concrete pylon", CAT.OBSTACLES, DEST + "Military/Barricades/BP_Military_Dest_Pylon", "a"),
    ("roadblock", "Roadblock", CAT.OBSTACLES, DEST + "Military/BP_Military_Dest_RoadBlock", "a"),
    ("boom_barrier", "Boom barrier", CAT.OBSTACLES, ENV + "OreMountains/Sites/Weighbridge/BP_OreWB_BoomBarrier", "a"),
    ("sandbags_corner", "Sandbag corner", CAT.OBSTACLES, DEST + "NaturalCover/SandBagWalls/BP_Cover_RusSandbags_Cornered", "a"),
    ("sandbags_double", "Double sandbag wall", CAT.OBSTACLES, DEST + "NaturalCover/SandBagWalls/BP_Cover_RusSandbags_DoubleStraight", "a"),
    ("sandbags_arc", "Curved sandbag wall", CAT.OBSTACLES, DEST + "NaturalCover/SandBagWalls/BP_Cover_RusSandbags_LongArc", "a"),
    ("sandbags_straight", "Straight sandbag wall", CAT.OBSTACLES, DEST + "NaturalCover/SandBagWalls/BP_Cover_RusSandbags_SingleStraight", "a"),
    ("sandbags_zigzag", "Zigzag sandbag wall", CAT.OBSTACLES, DEST + "NaturalCover/SandBagWalls/BP_Cover_RusSandbags_ZigZag", "a"),
    ("sandbags_aa", "Gun pit sandbags", CAT.OBSTACLES, ENV + "Prypyat/Airfield/Blueprints/BP_PrypyatSandbags_AA_Arc", "a"),
    ("repair_barricade", "Workshop barricade", CAT.OBSTACLES, ENV + "Prypyat/Airfield/Blueprints/BP_Prypyat_RepairBarricade", "a"),
    ("rubble_breastwork", "Rubble breastwork", CAT.OBSTACLES, ENV + "Berlin/RuinKit/Cover/BP_BerlinCover_06_Breastwork", "a"),

    # Trees. The mutated trees are crushable WpoTrees, without resource crystals.
    ("fir", "Fir", CAT.TREES, ENV + "WpoTreeFoliage/Firs/BP_WpoFir", "s"),
    ("fir_small", "Small fir", CAT.TREES, ENV + "WpoTreeFoliage/Firs/BP_WpoFir_Small", "s"),
    ("spruce", "Spruce", CAT.TREES, ENV + "WpoTreeFoliage/Spruces/BP_WpoSpruce_1", "s"),
    ("spruce_small", "Small spruce", CAT.TREES, ENV + "WpoTreeFoliage/Spruces/BP_WpoSpruce_Small", "s"),
    ("spruce_tall", "Tall spruce", CAT.TREES, ENV + "WpoTreeFoliage/Spruces/BP_WpoSpruce_Tall", "s"),
    ("spruce_dark", "Tall dark spruce", CAT.TREES, ENV + "WpoTreeFoliage/Spruces/BP_WpoSpruce_TallDark", "s"),
    ("broadleaf_large", "Large broadleaf tree", CAT.TREES, ENV + "WpoTreeFoliage/LeafTrees/BP_WpoLeafTree_Large", "s"),
    ("broadleaf_small", "Small broadleaf tree", CAT.TREES, ENV + "WpoTreeFoliage/SmallTrees/BP_WpoLeafTreeSmall", "s"),
    ("apple_tree", "Apple tree", CAT.TREES, ENV + "OrchardTrees/BP_OrchardTree_Apple_A", "s"),
    ("cherry_tree", "Cherry tree", CAT.TREES, ENV + "OrchardTrees/BP_OrchardTree_Cherry_A", "s"),
    ("orange_tree", "Orange tree", CAT.TREES, ENV + "OrchardTrees/BP_OrchardTree_Orange_A", "s"),
    ("pear_tree", "Pear tree", CAT.TREES, ENV + "OrchardTrees/BP_OrchardTree_Pear_A", "s"),
    ("birch", "Golden birch", CAT.TREES, ENV + "OreMountains/MineralFlora/Trees/BP_OreFlora_OchreBirch_8m", "s"),
    ("larch", "Tall larch", CAT.TREES, ENV + "OreMountains/MineralFlora/Trees/BP_OreFlora_OchreLarch_15m", "s"),
    ("larch_small", "Small larch", CAT.TREES, ENV + "OreMountains/MineralFlora/Trees/BP_OreFlora_OchreLarch_7m", "s"),
    ("red_broadleaf", "Red broadleaf tree", CAT.TREES, ENV + "OreMountains/MineralFlora/Trees/BP_OreFlora_RedBroadleaf_15m", "s"),
    ("rust_spruce", "Rust-red spruce", CAT.TREES, ENV + "OreMountains/MineralFlora/Trees/BP_OreFlora_RustSpruce_16m", "s"),
    ("dead_tree", "Dead tree", CAT.TREES, DEST + "BP_Scorch_Dest_DeadTree", "s"),
    ("dead_willow", "Dead willow", CAT.TREES, DEST + "BP_Scorch_Dest_DeadWillow", "s"),
    ("dead_pine", "Dead pine", CAT.TREES, ENV + "OderWarthe/Kit/Blueprints/BP_OW_DeadPine_01", "s"),
    ("dead_spruce", "Tall dead spruce", CAT.TREES, ENV + "Prypyat/DeadSpruces/BP_PolesieDeadSpruce_01_TallSentinel", "s"),
    ("dead_spruce_leaning", "Leaning dead spruce", CAT.TREES, ENV + "Prypyat/DeadSpruces/BP_PolesieDeadSpruce_02_BogLean", "s"),
    ("dead_spruce_snapped", "Snapped spruce", CAT.TREES, ENV + "Prypyat/DeadSpruces/BP_PolesieDeadSpruce_03_SnappedCrown", "s"),
    ("dead_spruce_uprooted", "Uprooted spruce", CAT.TREES, ENV + "Prypyat/DeadSpruces/BP_PolesieDeadSpruce_08_Uprooted", "s"),
    ("cocooned_tree", "Cocooned tree", CAT.TREES, ENV + "Prypyat/Phytophage/Trees/BP_PhytoTree_Cocooned", "s"),
    ("radixite_bottle_tree", "Radixite bottle tree", CAT.TREES, ENV + "RadixiteTrees/BP_RadTree_Giftlaub_Flaschenbaum", "s"),
    ("radixite_weeping_tree", "Weeping radixite tree", CAT.TREES, ENV + "RadixiteTrees/BP_RadTree_Giftlaub_Haengegift", "s"),
    ("radixite_thorn_crown", "Radixite thorn crown", CAT.TREES, ENV + "RadixiteTrees/BP_RadTree_Schwarzglut_Dornkrone", "s"),
    ("radixite_spike", "Radixite spike tree", CAT.TREES, ENV + "RadixiteTrees/BP_RadTree_Schwarzglut_Glutspitze", "s"),

    # Plants
    ("bush_1", "Bush 1", CAT.PLANTS, ENV + "WpoTreeFoliage/LeafTrees/BP_WpoBush_1", "sa"),
    ("bush_2", "Bush 2", CAT.PLANTS, ENV + "WpoTreeFoliage/LeafTrees/BP_WpoBush_2", "sa"),
    ("shrub_1", "Shrub 1", CAT.PLANTS, ENV + "NoCollision/Bushes/BP_Env_Bush_1", "sa"),
    ("shrub_2", "Shrub 2", CAT.PLANTS, ENV + "NoCollision/Bushes/BP_Env_Bush_2", "sa"),
    ("cactus", "Cactus", CAT.PLANTS, DEST + "Desert/BP_Desert_Dest_Cactus", "sa"),
    ("blue_cactus_large", "Large blue cactus bush", CAT.PLANTS, DEST + "NaturalCover/Cactus/BP_Cover_CactusBush_Large_Blue_01", "sa"),
    ("green_cactus_large", "Large green cactus bush", CAT.PLANTS, DEST + "NaturalCover/Cactus/BP_Cover_CactusBush_Large_Green_01", "sa"),
    ("blue_cactus_small", "Small blue cactus bush", CAT.PLANTS, DEST + "NaturalCover/Cactus/BP_Cover_CactusBush_Small_Blue_01", "sa"),
    ("green_cactus_small", "Small green cactus bush", CAT.PLANTS, DEST + "NaturalCover/Cactus/BP_Cover_CactusBush_Small_Green_01", "sa"),
    ("dead_brush", "Dead brush patch", CAT.PLANTS, ENV + "CrushableInstancedActor/DryScrub/BP_CrushableScrub_DeadBrush", ""),
    ("dry_grass", "Dry grass patch", CAT.PLANTS, ENV + "CrushableInstancedActor/DryScrub/BP_CrushableScrub_DryGrass", ""),
    ("thistles", "Thistle patch", CAT.PLANTS, ENV + "CrushableInstancedActor/DryScrub/BP_CrushableScrub_Thistle", ""),
    ("brambles", "Bramble thicket", CAT.PLANTS, ENV + "OreMountains/MineralFlora/Bushes/BP_OreFlora_BrambleThicket_Ochre", ""),
    ("bracken", "Golden bracken", CAT.PLANTS, ENV + "OreMountains/MineralFlora/Bushes/BP_OreFlora_OchreBracken", ""),
    ("broom", "Yellow broom", CAT.PLANTS, ENV + "OreMountains/MineralFlora/Bushes/BP_OreFlora_OchreBroom", ""),
    ("tussock", "Golden tussock grass", CAT.PLANTS, ENV + "OreMountains/MineralFlora/Bushes/BP_OreFlora_OchreTussock", ""),
    ("bilberry", "Red bilberry patch", CAT.PLANTS, ENV + "OreMountains/MineralFlora/Bushes/BP_OreFlora_RedBilberryMat", ""),
    ("dogwood", "Red dogwood", CAT.PLANTS, ENV + "OreMountains/MineralFlora/Bushes/BP_OreFlora_RedDogwood", ""),
    ("heath", "Rust-coloured heath", CAT.PLANTS, ENV + "OreMountains/MineralFlora/Bushes/BP_OreFlora_RustHeath", ""),
    ("rowan", "Rowan thicket", CAT.PLANTS, ENV + "OreMountains/MineralFlora/Bushes/BP_OreFlora_RustRowan", ""),

    # Rocks
    ("desert_stone_1", "Desert stone 1", CAT.ROCKS, DEST + "Desert/Stones/BP_Desert_Stone1", "sa"),
    ("desert_stone_2", "Desert stone 2", CAT.ROCKS, DEST + "Desert/Stones/BP_Desert_Stone2", "sa"),
    ("desert_cracked", "Cracked desert boulder", CAT.ROCKS, ENV + "Desert/DesertRocks/Blueprints/BP_DesertRock_L2_Cracked", "sa"),
    ("desert_pillar", "Desert rock pillar", CAT.ROCKS, ENV + "Desert/DesertRocks/Blueprints/BP_DesertRock_L4_Pillar", "sa"),
    ("desert_pile", "Desert rock pile", CAT.ROCKS, ENV + "Desert/DesertRocks/Blueprints/BP_DesertRock_L5_Pile", "sa"),
    ("desert_slab", "Desert rock slab", CAT.ROCKS, ENV + "Desert/DesertRocks/Blueprints/BP_DesertRock_L7_Slab", "sa"),
    ("desert_pair", "Twin desert rocks", CAT.ROCKS, ENV + "Desert/DesertRocks/Blueprints/BP_DesertRock_M5_Pair", "sa"),
    ("mountain_block", "Mountain boulder", CAT.ROCKS, ENV + "OreMountains/CrushableRocks/Blueprints/BP_OreRock_M01_Block", "sa"),
    ("mountain_wedge", "Wedge-shaped rock", CAT.ROCKS, ENV + "OreMountains/CrushableRocks/Blueprints/BP_OreRock_M02_Wedge", "sa"),
    ("mountain_split", "Split boulder", CAT.ROCKS, ENV + "OreMountains/CrushableRocks/Blueprints/BP_OreRock_M04_Split", "sa"),
    ("mountain_stack", "Stacked boulders", CAT.ROCKS, ENV + "OreMountains/CrushableRocks/Blueprints/BP_OreRock_M05_Stack", "sa"),
    ("rock_chunk", "Small rock", CAT.ROCKS, ENV + "OreMountains/CrushableRocks/Blueprints/BP_OreRock_S04_Chunk", "sa"),
    ("rock_shard", "Stone shard", CAT.ROCKS, ENV + "OreMountains/CrushableRocks/Blueprints/BP_OreRock_S06_Shard", "sa"),
    ("rock_low", "Low rock", CAT.ROCKS, ENV + "OreMountains/CrushableRocks/Blueprints/BP_OreRock_S07_Low", "sa"),
    ("rock_pair", "Pair of stones", CAT.ROCKS, ENV + "OreMountains/CrushableRocks/Blueprints/BP_OreRock_S08_Pair", "sa"),
    ("outcrop", "Rocky outcrop", CAT.ROCKS, ENV + "OreMountains/Rockworks/Blueprints/BP_OreRockwork_R01_Outcrop", "sa"),
    ("leaning_slab", "Leaning slab", CAT.ROCKS, ENV + "OreMountains/Rockworks/Blueprints/BP_OreRockwork_R03_LeaningSlab", "sa"),
    ("split_tor", "Split crag", CAT.ROCKS, ENV + "OreMountains/Rockworks/Blueprints/BP_OreRockwork_R04_SplitTor", "sa"),
    ("rock_tower", "Rock tower", CAT.ROCKS, ENV + "OreMountains/Rockworks/Blueprints/BP_OreRockwork_R07_Tower", "a"),
    ("desert_mountain", "Desert mountain", CAT.ROCKS, ENV + "Obstacles/Desert/BP_Desert_Obstacle_Mountain3", "a"),
    ("ironstone_fin", "Ironstone fin", CAT.ROCKS, ENV + "OreMountains/DrainedMiningPond/Blueprints/BP_Pond_IronstoneFin", ""),
    ("ochre_capstone", "Ochre capstone", CAT.ROCKS, ENV + "OreMountains/DrainedMiningPond/Blueprints/BP_Pond_OchreCapstone", ""),
    ("waterline_pillar", "Waterline pillar", CAT.ROCKS, ENV + "OreMountains/DrainedMiningPond/Blueprints/BP_Pond_SplitWaterlinePillar", ""),
    ("ice_block_1", "Ring of ice", CAT.ROCKS, ENV + "FrozenLake/IceKit/Blueprints/BP_FL_Ice_Sheared_C01", ""),
    ("ice_block_2", "Row of ice", CAT.ROCKS, ENV + "FrozenLake/IceKit/Blueprints/BP_FL_Ice_Sheared_E01", ""),
    ("ice_block_3", "Ice block", CAT.ROCKS, ENV + "FrozenLake/IceKit/Blueprints/BP_FL_Ice_Sheared_F01", ""),

    # Props
    ("barrel_stack", "Barrel stack", CAT.PROPS, DEST + "Airport/BP_Airport_Dest_BarrelStack", "sa"),
    ("crate_stack", "Crate stack", CAT.PROPS, DEST + "Airport/BP_Airport_Dest_CrateStack01", "sa"),
    ("crate_stack_alt", "Crate pile", CAT.PROPS, DEST + "Airport/BP_Airport_Dest_CrateStack02", "sa"),
    ("fuel_drums", "Fuel drums", CAT.PROPS, ENV + "Prypyat/Airfield/Blueprints/BP_Prypyat_FuelDrums", "sa"),
    ("service_crates", "Workshop crates", CAT.PROPS, ENV + "Prypyat/Airfield/Blueprints/BP_Prypyat_ServiceCrates", "sa"),
    ("wheel_chocks", "Wheel chocks", CAT.PROPS, ENV + "Prypyat/Airfield/Blueprints/BP_Prypyat_WheelChocks", ""),
    ("dumpster", "Dumpster", CAT.PROPS, ENV + "Props/BP_Dest_Indust_Dumpsters_1", ""),
    ("street_lamp", "Street lamp", CAT.PROPS, DEST + "Civilian/Poles/BP_Civilian_Dest_CrushablePoleLight", ""),
    ("yard_lamp", "Industrial light", CAT.PROPS, DEST + "Industrial/Poles/BP_Industrial_Dest_CrushablePoleLight_1", ""),
    ("rail_sign", "Railway sign", CAT.PROPS, ENV + "Prypyat/Signs/Blueprints/BP_PolesieRailSign_BlankRail", ""),
    ("pinsk_sign", "Pinsk road sign", CAT.PROPS, ENV + "Prypyat/Signs/Blueprints/BP_PolesieRoadSign_Pinsk", ""),
    ("headstones", "Headstone row", CAT.PROPS, ENV + "Berlin/Cemetery/BP_CMT_01_HeadstoneRow", ""),
    ("fallen_headstones", "Toppled headstones", CAT.PROPS, ENV + "Berlin/Cemetery/BP_CMT_05_ToppledStones", "sa"),
    ("grave_plot", "Walled grave plot", CAT.PROPS, ENV + "Berlin/Cemetery/BP_CMT_04_WalledPlot", ""),
    ("obelisk", "Obelisk", CAT.PROPS, ENV + "Berlin/Cemetery/BP_CMT_06_Obelisk", ""),
    ("wardrobe", "Wardrobe", CAT.PROPS, ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_01_Wardrobe", ""),
    ("iron_bed", "Iron bed", CAT.PROPS, ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_02_IronBed", ""),
    ("kitchen_table", "Kitchen table", CAT.PROPS, ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_03_KitchenTable", ""),
    ("fallen_chair", "Fallen chair", CAT.PROPS, ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_04_ChairFallen", "sa"),
    ("armchair", "Armchair", CAT.PROPS, ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_05_Armchair", ""),
    ("sofa", "Sofa", CAT.PROPS, ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_06_Sofa", ""),
    ("bathtub", "Bathtub", CAT.PROPS, ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_07_Bathtub", ""),
    ("stove", "Tiled stove", CAT.PROPS, ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_08_TiledStove", ""),
    ("piano", "Piano", CAT.PROPS, ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_09_Piano", ""),
    ("fallen_bookshelf", "Fallen bookcase", CAT.PROPS, ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_11_BookshelfFallen", "sa"),
    ("radiator", "Radiator", CAT.PROPS, ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_16_Radiator", ""),
    ("pram", "Pram", CAT.PROPS, ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_21_Pram", ""),
    ("luggage", "Trunk and suitcases", CAT.PROPS, ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_24_TrunkAndSuitcases", "sa"),
    ("barrel_crates", "Barrel and crates", CAT.PROPS, ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_30_BarrelAndCrates", "sa"),
    ("handcart", "Handcart", CAT.PROPS, ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_32_HandCart", ""),
    ("dead_log", "Fallen tree trunk", CAT.PROPS, DEST + "NaturalCover/Logs/BP_Cover_DeadTreeLog_01", "sa"),
    ("log", "Log", CAT.PROPS, DEST + "NaturalCover/Logs/BP_Cover_Log1", "sa"),
    ("rust_log", "Long red log", CAT.PROPS, ENV + "OreMountains/MineralFlora/Trees/BP_OreFlora_RustLog_7m", "sa"),
    ("clue_wagon", "Quarantine wagon", CAT.PROPS, ENV + "OderWarthe/Clues/BP_OW_Clue_QuarantineWagon", ""),
    ("sampling_camp", "Sampling camp", CAT.PROPS, ENV + "OderWarthe/Clues/BP_OW_Clue_SamplingCamp", ""),
    ("glasshouse_bench", "Glasshouse bench", CAT.PROPS, ENV + "Greenhouse/Cover/BP_GH_Cover_Bench_A", ""),
    ("glasshouse_corner", "Glasshouse corner wall", CAT.PROPS, ENV + "Greenhouse/Cover/BP_GH_Cover_Corner_A", ""),
    ("peat_sacks", "Peat sacks", CAT.PROPS, ENV + "Greenhouse/Props/BP_GHP_PeatSacks", ""),
    ("pot_pallets", "Pallets with pots", CAT.PROPS, ENV + "Greenhouse/Props/BP_GHP_PotPallets", ""),
    ("sapling_crates", "Crates with saplings", CAT.PROPS, ENV + "Greenhouse/Props/BP_GHP_SaplingCrates", ""),
    ("garden_trolleys", "Garden trolleys", CAT.PROPS, ENV + "Greenhouse/Props/BP_GHP_Trolleys", ""),
    ("kitchen_dresser", "Kitchen dresser", CAT.PROPS, ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_12_KitchenDresser", ""),
    ("writing_desk", "Desk", CAT.PROPS, ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_13_Desk", ""),
    ("road_cone", "Road cones", CAT.PROPS, ENV + "Obstacles/Airport/BP_Obs_Airport_RoadCone", ""),

    # Wrecks
    ("bus", "Abandoned bus", CAT.WRECKS, DEST + "Civilian/BP_Civilian_Dest_Bus", ""),
    ("van", "Abandoned van", CAT.WRECKS, ENV + "Props/OldCars/Cover/BP_Cover_OldCar_PanelVan", ""),
    ("pickup", "Abandoned pickup", CAT.WRECKS, ENV + "Props/OldCars/Cover/BP_Cover_OldCar_Pickup", ""),
    ("sedan", "Abandoned saloon car", CAT.WRECKS, ENV + "Props/OldCars/Cover/BP_Cover_OldCar_Sedan", ""),
    ("convertible", "Abandoned convertible", CAT.WRECKS, ENV + "Props/OldCars/Cover/BP_Cover_OldCar_Cabriolet", ""),
    ("wreck_is3", "IS-3 wreck", CAT.WRECKS, DEST + "Military/DestTanks/BP_Env_Destroyed_IS_3", ""),
    ("wreck_kv1e", "KV-1E wreck", CAT.WRECKS, DEST + "Military/DestTanks/BP_Env_Destroyed_KV1E", ""),
    ("wreck_panzer_38t", "Panzer 38(t) wreck", CAT.WRECKS, DEST + "Military/DestTanks/BP_Env_DestroyedPz38T", ""),
    ("wreck_panzer_ii", "Panzer II wreck", CAT.WRECKS, DEST + "Military/DestTanks/BP_Env_DestroyedPzII", ""),
    ("wreck_panzer_iii", "Panzer III wreck", CAT.WRECKS, DEST + "Military/DestTanks/BP_Env_DestroyedPzIII", ""),
    ("wreck_t34", "T-34 wreck", CAT.WRECKS, DEST + "Military/DestTanks/BP_Env_DestroyedT34", ""),
    ("salvage_tiger", "Tiger I salvage", CAT.WRECKS, ENV + "ScavengeObjects/DestroyedTanks/German/Heavy/Tiger1/ScavObj_Ger_Tiger1", "f"),
    ("salvage_panzer_iv", "Panzer IV salvage", CAT.WRECKS, ENV + "ScavengeObjects/DestroyedTanks/German/Medium/PZIV/ScavObj_Ger_PZIV", "f"),
    ("salvage_stug", "StuG salvage", CAT.WRECKS, ENV + "ScavengeObjects/DestroyedTanks/German/Medium/Stug/ScavObj_Ger_Stug", "f"),
    ("salvage_parts", "Vehicle parts", CAT.WRECKS, ENV + "ScavengeObjects/VehicleParts/ScavObj_VehicleParts1", "f"),
    ("salvage_radixite_dump", "Radixite stockpile", CAT.WRECKS, ENV + "ScavengeObjects/Radixite/BP_ScavObj_RadixiteDump", "f"),
    ("salvage_radixite_tank", "Radixite tank", CAT.WRECKS, ENV + "ScavengeObjects/Radixite/BP_ScavObj_RadixiteTank", "f"),
    ("hull_plating", "Ship plating", CAT.WRECKS, ENV + "Wrack/Breach/BP_WRK_Plating_A", "sa"),
    ("hull_frame", "Ship frame", CAT.WRECKS, ENV + "Wrack/Kit/Placeable/BP_WRK_FrameTall_A", ""),
    ("ship_hull", "Ship hull section", CAT.WRECKS, ENV + "Wrack/Kit/Placeable/BP_WRK_HullTall", ""),
    ("burnt_convoy_2", "Burnt convoy 2", CAT.WRECKS, ENV + "FrozenLake/BurntConvoy/Blueprints/BP_FL_BurntConvoy_C", ""),
    ("salvage_barge", "Salvage barge", CAT.WRECKS, ENV + "Berlin/Harbour/BP_Berlin_BargeSalvage", ""),
] + wb_catalog_units.ROWS

# Units of the enemy: id, name, kind, subtype. A new group starts with the first one.
UNITS = [
    ("mosin", "Mosin squad", "Squad", "Squad_Rus_Mosin"),
    ("mixed_squad", "Large mixed squad", "Squad", "Squad_Rus_LargeMixBasic"),
    ("armored_mosin", "Armoured Mosin squad", "Squad", "Squad_Rus_ArmoredMosin"),
    ("ptrs", "PTRS squad", "Squad", "Squad_Rus_Okhotnik"),
    ("large_ptrs", "Large PTRS squad", "Squad", "Squad_Rus_LargePTRS"),
    ("dyakonov", "Rifle grenade squad", "Squad", "Squad_Rus_Dyakonov"),
    ("korovin", "Korovin assault squad", "Squad", "Squad_Rus_KorovinAssault"),
    ("roks", "Flamethrower squad", "Squad", "Squad_Rus_ROKS3_PPSH"),
    ("hazmat_engineers", "Hazmat engineers", "Squad", "Squad_Rus_HazmatEngineers"),
    ("hazmat_bazooka", "Hazmat bazooka squad", "Squad", "Squad_Rus_HazmatBazooka"),
    ("red_hammer", "Red Hammer squad", "Squad", "Squad_Rus_RedHammer"),
    ("red_hammer_ptrs", "Red Hammer PTRS squad", "Squad", "Squad_Rus_RedHamerPTRS"),
    ("toxic_guard", "Toxic Guard squad", "Squad", "Squad_Rus_ToxicGuard"),
    ("kvarc", "Kvarc-77 cyborgs", "Squad", "Squad_Rus_Kvarc77"),
    ("tucha", "Tucha-12T cyborgs", "Squad", "Squad_Rus_Tucha12T"),
    ("cortex_officer", "Cortex officer", "Squad", "Squad_Rus_CortexOfficer"),
    ("maxim", "Maxim team", "Squad", "Squad_Rus_Maxim"),
    ("mortar_80", "80 mm mortar team", "Squad", "Squad_Rus_80mm_Mortar"),
    ("mortar_120", "120 mm mortar team", "Squad", "Squad_Rus_120mm_Mortar"),
    ("gun_53k", "45 mm gun crew", "Squad", "Squad_Rus_53K_45MM"),
    ("gun_zis", "76 mm ZiS gun crew", "Squad", "Squad_Rus_Zis_76MM"),
    ("gun_bs3", "100 mm gun crew", "Squad", "Squad_Rus_BS3_100MM"),
    ("gun_bofors", "Bofors crew", "Squad", "Squad_Rus_Bofors"),
    ("ba12", "BA-12", "Vehicle", "Tank_Ba12"),
    ("ba14", "BA-14", "Vehicle", "Tank_Ba14"),
    ("btr152a", "BTR-152A", "Vehicle", "Tank_BTR152A"),
    ("gaz_72k", "GAZ-MM 72-K", "Vehicle", "Tank_GAZMM_72K"),
    ("bm13", "BM-13 Katyusha", "Vehicle", "Tank_BM13"),
    ("bt7", "BT-7", "Vehicle", "Tank_BT7"),
    ("t26", "T-26", "Vehicle", "Tank_T26"),
    ("t70", "T-70", "Vehicle", "Tank_T70"),
    ("su76", "SU-76", "Vehicle", "Tank_SU_76"),
    ("t34_76", "T-34/76", "Vehicle", "Tank_T34_76"),
    ("t34_85", "T-34/85", "Vehicle", "Tank_T34_85"),
    ("t34_100", "T-34/100", "Vehicle", "Tank_T34_100"),
    ("t34e", "T-34E", "Vehicle", "Tank_T34E"),
    ("t34_aa", "T-34 AA", "Vehicle", "Tank_T34_AA"),
    ("t44_100", "T-44/100", "Vehicle", "Tank_T44_100L"),
    ("su85", "SU-85", "Vehicle", "Tank_SU_85"),
    ("su100", "SU-100", "Vehicle", "Tank_SU_100"),
    ("su122", "SU-122", "Vehicle", "Tank_SU_122"),
    ("t28", "T-28", "Vehicle", "Tank_T28"),
    ("t35", "T-35", "Vehicle", "Tank_T35"),
    ("smk", "SMK", "Vehicle", "Tank_SMK"),
    ("kv1", "KV-1", "Vehicle", "Tank_KV_1"),
    ("kv1e", "KV-1E", "Vehicle", "Tank_KV_1E"),
    ("kv2", "KV-2", "Vehicle", "Tank_KV_2"),
    ("kv3", "KV-3", "Vehicle", "Tank_KV3"),
    ("kv5", "KV-5", "Vehicle", "Tank_KV_5"),
    # Tank_SU_152 has no Blueprint in the game yet, so a placed one would never appear.
    #     ("su152", "SU-152", "Vehicle", "Tank_SU_152"),
    ("isu152", "ISU-152", "Vehicle", "Tank_ISU_152"),
    ("is1", "IS-1", "Vehicle", "Tank_IS_1"),
    ("is2", "IS-2", "Vehicle", "Tank_IS_2"),
    ("is3", "IS-3", "Vehicle", "Tank_IS_3"),
    ("is6", "IS-6", "Vehicle", "Tank_IS6"),
]


# The game has no pictures of Soviet squads, so infantry shows its main weapon.
# The KV-5 and BM-13 too: outside a match their turrets do not sit on the hull.
WEAPON_ICONS = {
    "mosin": "Mosin",
    "mixed_squad": "Fedrov_Avtomat",
    "armored_mosin": "Mosin",
    "ptrs": "PTRS_41_14_5MM",
    "large_ptrs": "PTRS_41_14_5MM",
    "dyakonov": "Dyakonov_RGL_41MM",
    "korovin": "Korovin_M1941_7_62MM",
    "roks": "ROKS3_Flamethrower",
    "hazmat_engineers": "SVT_40_7_62MM",
    "hazmat_bazooka": "Bazooka_50MM",
    "red_hammer": "PPSh_41_7_62MM",
    "red_hammer_ptrs": "PTRS_41_14_5MM",
    "toxic_guard": "ROKS3_Flamethrower",
    "kvarc": "PTRS_50MM",
    "tucha": "Fedrov_Avtomat",
    "cortex_officer": "PTRS_X_Tishina",
    "kv5": "ZIS_6_107MM",
    "bm13": "Katyusha_M13_132MM",
}


# German units for the forces of the players and of a German enemy, light to heavy: id, name, kind, subtype, picture of the game
# (None: T_WB_unit_<id>, drawn by wb_icons.sh). The game's training layout says which faction has which (WorldBuilderRosters).
PLAYER_UNITS = [
    ("ger_jager", "Jäger", "Squad", "Squad_Ger_JagerTruppKar98k", "Squads/T_Ger_Squad_Jager"),
    ("ger_scavengers", "Scavengers", "Squad", "Squad_Ger_Scavengers", "Squads/T_Ger_Squad_Scavengers"),
    ("ger_steel_fist", "Steel Fist", "Squad", "Squad_Ger_SteelFistAssaultSquad", "Squads/T_Squad_Ger_Faust"),
    ("ger_sniper", "Sniper", "Squad", "Squad_Ger_Gebirgsjagerin", "Squads/T_Ger_Squad_FemaleSniper"),
    ("ger_flame_troops", "Flame troops", "Squad", "Squad_Ger_FeuerSturm", "Squads/T_Ger_Squad_FLamm"),
    ("ger_vultures", "Vultures", "Squad", "Squad_Ger_Vultures", "Squads/T_Ger_Squad_VultureHazmats"),
    ("ger_lmg", "LMG squad", "Squad", "Squad_Ger_LMGSquad", "Squads/T_Ger_Squad_LMGSquad"),
    ("ger_sniper_team", "Sniper team", "Squad", "Squad_Ger_SniperTeam", "Squads/T_Ger_Squad_HazmatSnipers"),
    ("ger_pioneers", "Sturmpioniere", "Squad", "Squad_Ger_SturmPionieren", "Squads/T_Ger_Squad_SturmPioneers"),
    ("ger_grenadiers", "Panzergrenadiere", "Squad", "Squad_Ger_PanzerGrenadiere", "Squads/T_Ger_Squad_PanzerGrenadiers"),
    ("ger_iron_storm", "Iron Storm", "Squad", "Squad_Ger_IronStorm", "Squads/T_Ger_Squad_IronStorm"),
    ("ger_light_bringers", "Light Bringers", "Squad", "Squad_Ger_LightBringers", "Squads/T_Ger_Squad_HellBringers"),
    ("ger_sturmkommandos", "Sturmkommandos", "Squad", "Squad_Ger_SturmKommandos", "Squads/T_Ger_Squad_CortexCommander"),
    ("ger_elite_scavengers", "Elite Scavengers", "Squad", "Squad_Ger_EliteScavengers", "Squads/T_Ger_Squad_EliteScavengers"),
    ("ger_rail_troopers", "Rail Troopers", "Squad", "Squad_Ger_RailTroopers", "Squads/T_Ger_Squad_RailTroopers"),
    ("ger_felskrieger", "Felskrieger", "Squad", "Squad_Ger_FelsKrieger", "Squads/T_Ger_Squad_FelsKrieger"),
    ("ger_red_spine", "Red Spine", "Squad", "Squad_Ger_RedSpine", "Squads/T_Ger_Squad_RedSpine"),
    ("ger_pak38", "Pak 38", "Squad", "Squad_Ger_PaK38", "Squads/T_Ger_TeamWeapon_Pak38"),
    ("ger_pak40", "Pak 40", "Squad", "Squad_Ger_PaK40", "Squads/T_Ger_TeamWeapon_Pak40"),
    ("ger_flak37", "Flak 37 mm", "Squad", "Squad_Ger_37mmFlak", "Squads/T_Ger_TeamWeapon_Flak37"),
    ("ger_flak88", "Flak 88", "Squad", "Squad_Ger_88mmFlak", "Squads/T_Ger_TeamWeapon_Flak88"),
    ("ger_mortar", "Mortar 8 cm", "Squad", "Squad_Ger_GrW42_80mm", "Squads/T_Ger_TeamWeapon_GrW42"),
    ("ger_nebelwerfer", "Nebelwerfer", "Squad", "Squad_Ger_Nebelwerfer", "Squads/T_Ger_TeamWeapon_Nebelwerfer"),
    ("ger_lefh18", "leFH 18", "Squad", "Squad_Ger_LefH18", "Squads/T_Ger_TeamWeapon_LeFH18"),
    ("ger_sfh18", "sFH 18", "Squad", "Squad_Ger_SFH18_150mm", "Squads/T_Ger_TeamWeapon_SFH18"),
    ("ger_morser", "Mörser 21 cm", "Squad", "Squad_Ger_210MM_Morser", "Squads/T_Ger_TeamWeapon_Morser210"),
    ("ger_sdkfz250", "Sd.Kfz. 250", "Vehicle", "Tank_Sdkfz250", "ArmoredCar/T_Ger_ArmoredCar_Sdkfz250"),
    ("ger_sdkfz251", "Sd.Kfz. 251", "Vehicle", "Tank_Sdkfz251_Transport", "ArmoredCar/T_Ger_ArmoredCar_Sdkfz251_Transport"),
    ("ger_sdkfz250_37", "250 37 mm", "Vehicle", "Tank_Sdkfz250_37mm", None),
    ("ger_sdkfz251_mortar", "251 mortar", "Vehicle", "Tank_Sdkfz251_Mortar", "ArmoredCar/T_Ger_ArmoredCar_Sdkfz251_Mortar"),
    ("ger_sdkfz251_75", "251 7.5 cm", "Vehicle", "Tank_Sdkfz251_22", "ArmoredCar/T_Ger_ArmoredCar_Sdkfz251_75mm"),
    ("ger_sdkfz231", "Sd.Kfz. 231", "Vehicle", "Tank_Sdkfz_231", "ArmoredCar/T_Ger_ArmoredCar_Sdkfz_231"),
    ("ger_puma", "Puma", "Vehicle", "Tank_Puma", "ArmoredCar/T_Ger_ArmoredCar_Puma"),
    ("ger_sdkfz234_3", "Sd.Kfz. 234/3", "Vehicle", "Tank_Sdkfz_232_3", "ArmoredCar/T_Ger_ArmoredCar_Sdkfz234_3"),
    ("ger_panzerwerfer", "Panzerwerfer", "Vehicle", "Tank_Panzerwerfer", "ArmoredCar/T_Ger_ArmoredCar_Panzerwerfer"),
    ("ger_flakvierling", "Flakvierling", "Vehicle", "Tank_Sdkfz_7_Flakvierling", "ArmoredCar/T_Ger_ArmoredCar_Sdkfz7_Flakvierling"),
    ("ger_sdkfz140", "Sd.Kfz. 140", "Vehicle", "Tank_Sdkfz_140", "LightTanks/T_Ger_LightTank_Sdkfz_140"),
    ("ger_pz1_15cm", "Panzer I 15 cm", "Vehicle", "Tank_PzI_15cm", "LightTanks/T_Ger_LightTank_Panzer1_150MM"),
    ("ger_panzerjager", "Panzerjäger I", "Vehicle", "Tank_PzJager", "LightTanks/T_Ger_LightTank_JagdPz"),
    ("ger_pz38t", "Panzer 38(t)", "Vehicle", "Tank_Pz38t", "LightTanks/T_Ger_LightTank_Panzer38t"),
    ("ger_pz38t_r", "Panzer 38(t) R", "Vehicle", "Tank_Pz38t_R", "LightTanks/T_Ger_LightTank_Panzer38t_R"),
    ("ger_pz38t_rail", "38(t) railgun", "Vehicle", "Tank_Pz38t_RailGun", "LightTanks/T_Ger_LightTank_Pz38_Rail"),
    ("ger_pz2", "Panzer II F", "Vehicle", "Tank_PzII_F", "LightTanks/T_Ger_LightTank_PanzerII_F"),
    ("ger_luchs", "Luchs", "Vehicle", "Tank_PzII_Luchs", "LightTanks/T_Ger_LightTank_PanzerII_Luchs"),
    ("ger_pzjager_laser", "Laser Panzerjäger", "Vehicle", "Tank_PzJagerLaser", "LightTanks/T_Ger_LightTank_PzJager_Laser"),
    ("ger_wespe", "Wespe", "Vehicle", "Tank_Wespe", "LightTanks/T_Ger_LightTank_Wespe"),
    ("ger_marder", "Marder", "Vehicle", "Tank_Marder", "LightTanks/T_Ger_LightTank_Marder"),
    ("ger_hetzer", "Hetzer", "Vehicle", "Tank_Hetzer", "LightTanks/T_Ger_LightTank_Hetzer"),
    ("ger_pz3_j", "Panzer III J", "Vehicle", "Tank_PzIII_J", "MediumTanks/T_Ger_MediumTank_PanzerIII_J"),
    ("ger_pz3_m", "Panzer III M", "Vehicle", "Tank_PzIII_M", "MediumTanks/T_Ger_MediumTank_PzIII_M"),
    ("ger_pz3_flame", "Panzer III Fl", "Vehicle", "Tank_PzIII_FLamm", "MediumTanks/T_Ger_MediumTank_PZIIIFLamm"),
    ("ger_pz3_aa", "Panzer III AA", "Vehicle", "Tank_PzIII_AA", "MediumTanks/T_Ger_MediumTank_PZIIIAA"),
    ("ger_stug", "StuG III", "Vehicle", "Tank_Stug", "MediumTanks/T_Ger_MediumTank_StugIII"),
    ("ger_pz4_f1", "Panzer IV F1", "Vehicle", "Tank_PzIV_F1", "MediumTanks/T_Ger_MediumTank_PZIV_F"),
    ("ger_pz4_g", "Panzer IV G", "Vehicle", "Tank_PzIV_G", "MediumTanks/T_Ger_MediumTank_PanzerIV_G"),
    ("ger_pz4_h", "Panzer IV H", "Vehicle", "Tank_PzIV_H", "MediumTanks/T_Ger_MediumTank_PZIV_H"),
    ("ger_pz4_rockets", "Panzer IV rockets", "Vehicle", "Tank_PZIV_Rockets", "MediumTanks/T_Ger_MediumTank_PZIV_Rockets"),
    ("ger_pz4_70", "Panzer IV/70", "Vehicle", "Tank_PzIV_70", None),
    ("ger_brummbar", "Brummbär", "Vehicle", "Tank_Brumbar", "MediumTanks/Ger_MediumTank_Brummbar"),
    ("ger_jaguar", "Jaguar", "Vehicle", "Tank_Jaguar", "MediumTanks/T_Ger_MediumTank_Jaguar"),
    ("ger_panther_d", "Panther D", "Vehicle", "Tank_PantherD", None),
    ("ger_panther", "Panther G", "Vehicle", "Tank_PantherG", "HeavyTanks/T_Ger_HeavyTank_Panther_G"),
    ("ger_panther2", "Panther II", "Vehicle", "Tank_PantherII", "HeavyTanks/T_Ger_HeavyTank_PantherII"),
    ("ger_e25", "E 25", "Vehicle", "Tank_E25", None),
    ("ger_e50", "E 50", "Vehicle", "Tank_E50", None),
    ("ger_jagdpanther", "Jagdpanther", "Vehicle", "Tank_JagdPanther", "HeavyTanks/T_Ger_HeavyTank_Jagdpanther"),
    ("ger_tiger_h1", "Tiger H1", "Vehicle", "Tank_TigerH1", "HeavyTanks/T_Ger_HeavyTank_TigerH1"),
    ("ger_tiger", "Tiger E", "Vehicle", "Tank_Tiger", "HeavyTanks/T_Ger_HeavyTank_Tiger1"),
    ("ger_tiger_rail", "Tiger railgun", "Vehicle", "Tank_TigerRail", "HeavyTanks/T_Ger_HeavyTank_Tiger1_Rail"),
    ("ger_tiger105", "Tiger 105", "Vehicle", "Tank_Tiger105", "HeavyTanks/T_Ger_HeavyTank_Tiger105"),
    ("ger_king_tiger", "King Tiger", "Vehicle", "Tank_KingTiger", "HeavyTanks/T_Ger_HeavyTank_TigerII"),
    ("ger_e75", "E 75", "Vehicle", "Tank_E75", None),
    ("ger_jagdtiger", "Jagdtiger", "Vehicle", "Tank_JagdTiger", None),
    ("ger_sturmtiger", "Sturmtiger", "Vehicle", "Tank_SturmTiger", "HeavyTanks/T_Ger_HeavyTank_SturmTiger"),
    ("ger_maus", "Maus", "Vehicle", "Tank_Maus", "HeavyTanks/T_Ger_HeavyTank_Maus"),
    ("ger_e100", "E 100", "Vehicle", "Tank_E100", "HeavyTanks/T_Ger_HeavyTank_E100"),
]


def _inspect_entries():
    """Load every class once per row. The first row reserves its ID and path."""
    seen_ids = {}
    seen_paths = {}
    for index, row in enumerate(ENTRIES, 1):
        entry_id, _, _, path, _ = row
        problems = []
        # FNames and asset package lookups are case-insensitive.
        for label, value, seen in (("id", entry_id, seen_ids), ("path", path, seen_paths)):
            first = seen.setdefault(value.casefold(), index)
            if first != index:
                problems.append(f"duplicate {label} (first used by row {first})")

        actor_class = None
        try:
            actor_class = unreal.EditorAssetLibrary.load_blueprint_class(path)
            if actor_class is None:
                problems.append("missing Blueprint class")
            else:
                # UBlueprint exports the generated class flags as a decimal registry tag.
                data = unreal.EditorAssetLibrary.find_asset_data(path)
                flags = data.get_tag_value("ClassFlags")
                if flags is None or flags == "":
                    problems.append("missing ClassFlags tag")
                elif int(flags) & 0x00000001:  # CLASS_Abstract
                    problems.append("abstract Blueprint class")
        except Exception as error:
            reason = "missing or unloadable Blueprint class" if actor_class is None else "cannot read ClassFlags"
            problems.append(f"{reason}: {error}")

        yield row, actor_class, [f"Row {index} ({entry_id}, {path}): {problem}" for problem in problems]


def audit():
    """Report all row errors without creating assets or spawning actors."""
    problems = [problem for _, _, errors in _inspect_entries() for problem in errors]
    problems += wb_catalog_doodads.audit(row[0] for row in ENTRIES)
    problems += wb_catalog_units.audit(UNITS, PLAYER_UNITS, _spawnable_classes())
    for problem in problems:
        unreal.log_warning(problem)
    return problems


def _icon(name):
    """The palette picture made by wb_icons.sh, or None before that ran."""
    path = f"{ROOT}/Icons/T_WB_{name}"
    return unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None


def _make_theme(theme_id, name, description, layers):
    template_path = f"{ROOT}/Maps/WB_Template_{theme_id}"
    template = unreal.load_asset(template_path)
    if template is None:
        raise RuntimeError(f"Missing landscape template {template_path}")
    theme = unreal.WorldBuilderLandscapeTheme()
    theme.set_editor_property("id", theme_id)
    theme.set_editor_property("display_name", name)
    theme.set_editor_property("description", description)
    theme.set_editor_property("template_map", template)
    theme.set_editor_property("layer_display_names", layers)
    theme.set_editor_property("icon", _icon(f"Landscape_{theme_id}"))
    icons = {layer: _icon(f"Layer_{theme_id}_{layer}") for layer in layers}
    theme.set_editor_property("layer_icons", {layer: icon for layer, icon in icons.items() if icon})
    return theme


def _make_entry(row, actor_class):
    entry_id, name, category, path, flags = row
    entry = unreal.WorldBuilderCatalogEntry()
    if actor_class is None:
        # only_valid=False keeps even unresolved soft references for inspection.
        asset_name = path.rsplit("/", 1)[1]
        entry.import_text(f'(ActorClass="{path}.{asset_name}_C")')
    else:
        entry.set_editor_property("actor_class", actor_class)
    entry.set_editor_property("id", entry_id)
    entry.set_editor_property("display_name", name)
    entry.set_editor_property("category", category)
    entry.set_editor_property("icon", _icon(entry_id))
    entry.set_editor_property("align_to_slope", "a" in flags)
    entry.set_editor_property("can_scatter", "s" in flags)
    entry.set_editor_property("can_scale", "f" not in flags)
    wb_catalog_units.finish_entry(entry, entry_id)
    wb_catalog_facts.finish_entry(entry, row, actor_class)
    return entry


def _spawnable_classes():
    """The class that the game's spawner has for each subtype."""
    spawner = unreal.get_default_object(unreal.EditorAssetLibrary.load_blueprint_class(SPAWNER))
    classes = {}
    for prop in ("setup_light_rus_vehicles", "setup_medium_rus_vehicles", "setup_heavy_rus_vehicles", "setup_rus_squads",
                 "setup_light_ger_vehicles", "setup_medium_ger_vehicles", "setup_heavy_ger_vehicles", "setup_ger_squads"):
        for option in spawner.get_editor_property(prop):
            for subtype in re.findall(r"(?:TankSubtype|SquadSubtype)=(\w+)", option.export_text()):
                unit_class = option.get_editor_property("unit_class")
                if unit_class:
                    classes[subtype] = unit_class
    return classes


def write_unit_models():
    """Lists the vehicles and crewed guns for wb_icons.sh units. Infantry gets the picture of its weapon instead."""
    classes = _spawnable_classes()
    lines = []
    for unit_id, _, kind, subtype in wb_catalog_units.list_units_without_picture(UNITS, PLAYER_UNITS):
        if unit_id in WEAPON_ICONS:
            continue
        model = classes.get(subtype)
        if model and kind == "Squad":
            defaults = unreal.get_default_object(model)
            try:
                model = defaults.get_editor_property("team_weapon_class")
            except Exception:
                model = None
        if model:
            lines.append(f"unit_{unit_id} {model.get_path_name()}")
    with open(UNIT_MODELS, "w", encoding="utf-8") as file:
        file.write("\n".join(lines) + "\n")
    return lines


def _unit_icon(unit_id):
    if unit_id in WEAPON_ICONS:
        brush = unreal.load_asset(WEAPON_PICTURES + WEAPON_ICONS[unit_id])
        return brush.get_editor_property("brush").get_editor_property("resource_object") if brush else None
    return _icon("unit_" + unit_id)


def _make_units():
    spawnable = _spawnable_classes()
    units = []
    rows = [(*row, None) for row in UNITS] + PLAYER_UNITS
    for unit_id, name, kind, subtype, picture in rows:
        if subtype not in spawnable:
            unreal.log_warning(f"unit {unit_id}: the spawner has no class for {subtype}")
            continue
        unit = unreal.EnemyPlacementUnit()
        field = "VehicleSubtype" if kind == "Vehicle" else "SquadSubtype"
        unit.import_text(f"(Kind={kind},{field}={subtype})")
        entry = unreal.WorldBuilderUnitEntry()
        entry.set_editor_property("id", unit_id)
        entry.set_editor_property("display_name", name)
        entry.set_editor_property("unit", unit)
        entry.set_editor_property("is_for_player", unit_id.startswith("ger_"))
        icon = unreal.load_asset(UNIT_PICTURES + picture) if picture else _unit_icon(unit_id)
        if icon is None:
            unreal.log_warning(f"unit {unit_id}: no picture")
        else:
            entry.set_editor_property("icon", icon)
        units.append(entry)
    return units


def _load_or_create_catalog():
    path = f"{ROOT}/{CATALOG}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        asset = unreal.load_asset(path)
    else:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.WorldBuilderCatalog)
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        asset = tools.create_asset(CATALOG, ROOT, unreal.WorldBuilderCatalog, factory)
    if not isinstance(asset, unreal.WorldBuilderCatalog):
        raise RuntimeError(f"Could not load or create WorldBuilderCatalog at {path}")
    return asset


def build(only_valid=True):
    """Replace all arrays and return the saved catalog. Pass False to retain rows with audit errors."""
    entries = []
    counts = Counter()
    problem_count = 0
    for row, actor_class, errors in _inspect_entries():
        problem_count += len(errors)
        for error in errors:
            unreal.log_warning(error)
        if only_valid and errors:
            continue
        entries.append(_make_entry(row, actor_class))
        counts[row[2].name] += 1

    if only_valid and not entries:
        raise RuntimeError("No valid catalog entries. Refusing to overwrite the catalog.")

    for entry in wb_catalog_units.make_entries(UNITS, PLAYER_UNITS, _spawnable_classes(), _icon, _unit_icon):
        entries.append(entry)
        counts[entry.get_editor_property("category").name] += 1

    for entry in wb_catalog_doodads.make_entries(_icon, [str(entry.get_editor_property("id")) for entry in entries]):
        entries.append(entry)
        counts[entry.get_editor_property("category").name] += 1

    themes = [_make_theme(theme_id, *values) for theme_id, values in LANDSCAPES.items()]
    catalog = _load_or_create_catalog()
    catalog.set_editor_property("landscapes", themes)
    catalog.set_editor_property("entries", entries)
    units = _make_units()
    catalog.set_editor_property("units", units)
    if not unreal.EditorAssetLibrary.save_loaded_asset(catalog, only_if_is_dirty=False):
        raise RuntimeError(f"Could not save {ROOT}/{CATALOG}")

    print(f"{CATALOG}: {len(themes)} landscapes, {len(entries)} entries, {len(units)} units, {problem_count} problems")
    for category in counts:
        print(f"  {category}: {counts[category]}")
    wb_catalog_facts.write_found()
    return catalog

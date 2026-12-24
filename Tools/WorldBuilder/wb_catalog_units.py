"""The things with an owner in DA_WorldBuilderCatalog: buildings, expansions, pits, barriers, trenches, vehicles, squads, aircraft.

Part of wb_catalog_build.py, which calls ROWS, finish_entry() and make_entries(). IDs are part of saved maps: the enemy_ ids are
from before units had owners and keep that name, although anybody can own these buildings now.

Left out, because it would not work in a match:
- The headquarters of both sides: the game takes the first one of a player for the base, so a second one confuses it.
- The Kaskade of the refinery and the armour skirt rack: they work for the building that they are attached to.
- The Soviet wall platforms A to E: they are mounted on a wall that already stands.
- Mines, and the sandbag wall with soldiers in it: squads lay these, and they need that squad.
- Reconnaissance, bomber and transport aircraft of the commander abilities: they fly one route and leave.
"""
import unreal


CAT = unreal.WorldBuilderCategory
BXP = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/"
GER = BXP + "GerBxps/"
PITS = BXP + "GerPits/Ger_BXP_GerPit_"
RUS = BXP + "RusBuildings/"
RUS_BUNKERS = BXP + "RusBunkers/Rus_BXP_"
TRUCKS = "/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/"
COMM = TRUCKS + "GerT2/CommunicationsCenter/BXPs/"
FIELD = "/Game/RTS_Survival/Blueprints/Squads/FieldConstructions/"
SOVIET_GUNS = "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/"
AIRCRAFT = "/Game/RTS_Survival/Blueprints/Aircraft/"
PICTURES = "/Game/RTS_Survival/Textures/GameUI/UnitIcons/"
BXP_PICTURES = "Ger/BuildingExpansions/T_Ger_Bxp_"
TRENCH_CLASS = "/Script/RTS_Survival.RTSFieldTrench"

# Stable ID, palette label, category, Blueprint package, flags, picture of the game (None: T_WB_<id>, drawn by wb_icons.sh).
_SOVIET = [
    ("enemy_barracks", "Barracks", CAT.ENEMY_BUILDINGS, RUS + "Rus_Building_Barracks"),
    ("enemy_factory", "Tank factory", CAT.ENEMY_BUILDINGS, RUS + "Rus_Building_Factory"),
    ("enemy_platform_factory", "Platform factory", CAT.ENEMY_BUILDINGS, RUS + "Rus_Building_PlatformFactory"),
    ("enemy_assembly_yard", "Assembly yard", CAT.ENEMY_BUILDINGS, RUS + "AssemblyYard/Rus_Building_AssemblyYard"),
    ("enemy_research_center", "Research centre", CAT.ENEMY_BUILDINGS, RUS + "Rus_Building_ResearchCenter"),
    ("enemy_control_tower", "Air control tower", CAT.ENEMY_BUILDINGS, RUS + "AirControlTower/Rus_Building_AirControlTower"),
    ("enemy_airdrop_field", "Air drop field", CAT.ENEMY_BUILDINGS, RUS + "AirDropField/Rus_Bxp_AirDropField"),
    ("enemy_refinery", "Refinery", CAT.ENEMY_BUILDINGS, RUS + "SovietRefinery/Rus_Building_SovietRefinery_A1"),
    ("enemy_refinery_large", "Large refinery", CAT.ENEMY_BUILDINGS, RUS + "SovietRefinery/Rus_Building_SovietRefinery_G2"),
    ("enemy_cooling_towers", "Cooling towers", CAT.ENEMY_BUILDINGS, RUS + "Rus_Building_CoolingTowers"),
    ("enemy_admin_bunker", "Command bunker", CAT.ENEMY_BUILDINGS, RUS + "Rus_Building_AdminBunker"),
    ("enemy_large_tent", "Large tent", CAT.ENEMY_BUILDINGS, RUS + "Rus_Building_LargeTent"),
    ("enemy_ammo_storage", "Ammunition storage", CAT.ENEMY_BUILDINGS, RUS + "Rus_Building_AmmoStorage"),
    ("enemy_supplies", "Supply dump", CAT.ENEMY_BUILDINGS, RUS + "Rus_Building_Supplies"),
    ("enemy_fuel_storage", "Fuel storage", CAT.ENEMY_BUILDINGS, RUS + "Rus_Building_FuelStorage"),
    ("enemy_fuel_storage_large", "Large fuel storage", CAT.ENEMY_BUILDINGS, RUS + "Rus_Building_FuelStorageLarge"),
    ("enemy_fuel_tank", "Fuel tank", CAT.ENEMY_BUILDINGS, RUS + "Rus_Building_FuelStorageTank"),
    ("enemy_construction_crane", "Construction crane", CAT.ENEMY_BUILDINGS, RUS + "ConstructionCrane/Rus_Bxp_ConstructionCrane"),
    ("enemy_container_hut", "Container hut", CAT.EXPANSIONS, RUS + "Rus_Bxp_ContainerHut"),
    ("enemy_megaphone", "Loudspeaker mast", CAT.EXPANSIONS, RUS + "Rus_Bxp_Megaphone"),
    ("enemy_repair_post", "Repair post", CAT.EXPANSIONS, RUS + "RepairPost/Rus_Bxp_RepairPost"),
    ("enemy_cold_mortar", "Cold mortar", CAT.WEAPON_PITS, RUS + "ColdMortar/Rus_Bxp_ColdMortar"),
    ("enemy_guard_tower", "Guard tower", CAT.WEAPON_PITS, RUS_BUNKERS + "GuardTower"),
    ("enemy_guard_tower_mg", "Machine gun tower", CAT.WEAPON_PITS, RUS_BUNKERS + "GuardTowerMG"),
    ("enemy_mg_bunker", "Machine gun bunker", CAT.WEAPON_PITS, RUS_BUNKERS + "MGBunker"),
    ("enemy_autocannon_bunker", "Autocannon bunker", CAT.WEAPON_PITS, RUS_BUNKERS + "AutoCnBunker"),
    ("enemy_zis_bunker", "ZiS gun bunker", CAT.WEAPON_PITS, RUS_BUNKERS + "Bunker02_ZIS"),
    ("enemy_gun_bunker", "Gun bunker", CAT.WEAPON_PITS, RUS_BUNKERS + "RusBunker03"),
    ("enemy_heavy_bunker", "Heavy bunker", CAT.WEAPON_PITS, RUS_BUNKERS + "Bunker05"),
    ("enemy_dome_bunker", "Dome bunker", CAT.WEAPON_PITS, RUS_BUNKERS + "DomeBunker"),
    ("enemy_long_bunker", "Long camouflaged bunker", CAT.WEAPON_PITS, RUS_BUNKERS + "LongCamoBunker"),
    ("enemy_fortress", "Fortress", CAT.WEAPON_PITS, RUS_BUNKERS + "MegaBunker_1"),
    ("enemy_fortress_large", "Large fortress", CAT.WEAPON_PITS, RUS_BUNKERS + "MegaBunker_2"),
    ("enemy_bofors", "Bofors position", CAT.WEAPON_PITS, RUS_BUNKERS + "Bofors"),
    ("enemy_53k_pit", "45 mm gun pit", CAT.WEAPON_PITS, BXP + "Rus53KPit/Rus_BXP_53KPit"),
    ("enemy_bs3_pit", "100 mm gun pit", CAT.WEAPON_PITS, BXP + "RusBS3Pit/Rus_BXP_BS3Pit"),
    ("enemy_ampulomet_pit", "Ampulomet pit", CAT.WEAPON_PITS, BXP + "RusAmpulometPit/Rus_BXP_AmpulometPit"),
    ("enemy_dshk_pit", "DShK pit", CAT.WEAPON_PITS, BXP + "RusDShKPit/Rus_BXP_DShKPit"),
    ("enemy_mortar_pit", "120 mm mortar pit", CAT.WEAPON_PITS, BXP + "RusMortarPit/Rus_BXP_120MortarPit"),
    ("rus_b4_pit", "B-4 howitzer pit", CAT.WEAPON_PITS, SOVIET_GUNS + "B4_203MM/Pit/Rus_BXP_B4HowitzerPit"),
    ("rus_ml20_pit", "ML-20 howitzer pit", CAT.WEAPON_PITS, SOVIET_GUNS + "ML20_152MM/Pit/Rus_BXP_ML20Pit"),
    ("enemy_wall", "Wall", CAT.BARRIERS, RUS + "Wall/Rus_Building_Wall"),
    ("enemy_wall_half", "Half wall", CAT.BARRIERS, RUS + "Wall/Rus_Building_WallHalf"),
    ("enemy_wall_quarter", "Quarter wall", CAT.BARRIERS, RUS + "Wall/Rus_Building_WallQuarter"),
    ("enemy_wall_flag", "Wall with flag", CAT.BARRIERS, RUS + "Wall/Rus_Building_WallFlag"),
    ("enemy_wall_corner", "Wall corner", CAT.BARRIERS, RUS + "Wall/Rus_Building_WallInnerCorner"),
    ("enemy_gate", "Gate", CAT.BARRIERS, RUS + "Wall/Rus_Building_GateWired"),
    ("rus_hedgehog", "Tank hedgehog", CAT.BARRIERS, FIELD + "Rus_Hedgehog_FieldConstruction"),
    ("rus_road_block", "Concrete road block", CAT.BARRIERS, FIELD + "RRus_Barrier_FieldConstruction"),
    ("rus_yak3", "Yak-3", CAT.AIRCRAFT, AIRCRAFT + "RusAircraft/Yastreb/Rus_Yak3_Aircraft"),
    ("rus_mig21", "MiG-21", CAT.AIRCRAFT, AIRCRAFT + "RusAircraft/Molniya/Rus_MiG21_Aircraft"),
    ("rus_su2", "Su-2", CAT.AIRCRAFT, AIRCRAFT + "RusAircraft/Ivanov/Rus_Su2_Aircraft"),
    ("rus_su2_attack", "Su-2 ground attack", CAT.AIRCRAFT, AIRCRAFT + "RusAircraft/Ivanov/Rus_Su2_Aircraft_Attack"),
    ("rus_pe2", "Pe-2", CAT.AIRCRAFT, AIRCRAFT + "RusAircraft/PE2/Rus_PE2_Aircraft_3x250"),
    ("rus_il2", "Il-2 Sturmovik", CAT.AIRCRAFT, AIRCRAFT + "RusAircraft/Sturmovic/Rus_Aircraft_Sturmovic"),
]

# Left out: the small solar panel has no mesh, and the sniper loft, the requisition office and the MG nests of the
# communication centre hang in the air without their building.
_GERMAN = [
    ("ger_solar_large", "Large solar panel", CAT.EXPANSIONS, BXP + "Childs/Economic/BigSolarEXP/BXP_Solar_Big", "SolarLarge"),
    ("ger_supply_crane", "Supply crane", CAT.EXPANSIONS, GER + "SupplyCrane/Ger_Bxp_SupplyCrane", "SupplyCrane"),
    ("ger_repair_post", "Repair post", CAT.EXPANSIONS, GER + "RepairPost/Ger_Bxp_RepairPost", None),
    ("ger_barracks_fuel", "Barracks fuel cell", CAT.EXPANSIONS, GER + "Barracks/FuelCell/Ger_Bxp_BarracksFuelExpansion", "BarracksFuelCell"),
    ("ger_barracks_reactor", "Barracks reactor", CAT.EXPANSIONS, GER + "Barracks/RadixReactor/Ger_Bxp_BarracksReactorExpansion", "BarracksRadixReactor"),
    ("ger_forge_fuel", "Forge fuel storage", CAT.EXPANSIONS, GER + "Forge/RadixFuel/Ger_Bxp_LFactoryFuelExpansion", "ForgeFuelStorage"),
    ("ger_forge_reactor", "Forge reactor", CAT.EXPANSIONS, GER + "Forge/RadixReactor/Ger_Bxp_LFactoryRadixiteReactor", "ForgeRadixReactor"),
    ("ger_forge_schreck", "Panzerschreck frame", CAT.EXPANSIONS, GER + "Forge/SchreckFrame/Ger_Bxp_LFactorySchreckFrame", "ForgeSchreckFrame"),
    ("ger_harvester_hub", "Harvester hub", CAT.EXPANSIONS, GER + "HQ/HarvesterHub/Ger_Bxp_HQHarvesterHub", "HQHarvesterHub"),
    ("ger_radar", "Radar", CAT.EXPANSIONS, GER + "HQ/HQRadar/Ger_Bxp_HQRadar", "HQRadarPlacard"),
    ("ger_repair_bay", "Repair bay", CAT.EXPANSIONS, GER + "HQ/RepairHub/Ger_Bxp_HQRepairBay", "HQRepairBay"),
    ("ger_radio_van", "Radio van", CAT.EXPANSIONS, GER + "MechDepot/RadioVan/Ger_Bxp_MechDepotRadioVan", "MechDepotRadioVan"),
    ("ger_rocket_workshop", "Rocket workshop", CAT.EXPANSIONS, GER + "MechDepot/WurfrahmenShop/Ger_Bxp_MechDepotWurfrahmenShop", "MechDepotWurfrahmenShop"),
    ("ger_smelter", "Smelter", CAT.EXPANSIONS, GER + "MetalVault/Smelter/Ger_Bxp_MetalVaultSmelter", "MetalVaultSmelter"),
    ("ger_converter", "Radixite converter", CAT.EXPANSIONS, GER + "Refinery/RadixConvert/Ger_Ref_Converter", "RefConverter"),
    ("ger_cipher_room", "Cipher room", CAT.EXPANSIONS, COMM + "CipherRoom/Ger_Bxp_CommCipherRoom", "CommCipherRoom"),
    ("ger_observation_post", "Observation post", CAT.EXPANSIONS, COMM + "ObservationPost/Ger_Bxp_CommObservationPost", "CommObservationPost"),
    ("ger_hq_flak", "Flak platform", CAT.WEAPON_PITS, GER + "HQ/HQFlakDefense/Ger_Bxp_HQPlatform", "HQPlatform"),
    ("ger_hq_laser", "Laser platform", CAT.WEAPON_PITS, GER + "HQ/HQLaser/Ger_Bxp_HQLaserPlatform", "HQLaserPlatform"),
    ("ger_hq_tower", "Defence tower", CAT.WEAPON_PITS, GER + "HQ/HQTower/Ger_Bxp_HQTower", "HQTower"),
    ("ger_flak_stand", "Refinery flak stand", CAT.WEAPON_PITS, GER + "Refinery/FlakStand/Ger_Bxp_RefineryFlakStand", "RefFlakStand"),
    ("ger_panther_turret", "Panther turret", CAT.WEAPON_PITS, GER + "Experimental/Pantherturm/Ger_Bxp_ExperimentalPantherturm", "ExperimentalPantherturm"),
    ("ger_mg_tower", "MG tower", CAT.WEAPON_PITS, BXP + "GerPits/MGTower/Ger_BXP_GerMGTower", None),
    ("ger_mg42_pit", "Twin MG 42 pit", CAT.WEAPON_PITS, BXP + "GerPits/TwinMG42Pit/Ger_BXP_GerPit_TwinMG42", "PitTwinMG42"),
    ("ger_schreck_pit", "Panzerschreck pit", CAT.WEAPON_PITS, PITS + "Panzerschreck", "PitPanzerschreck"),
    ("ger_puppchen_pit", "Püppchen pit", CAT.WEAPON_PITS, PITS + "Puppchen", "PitPuppchen"),
    ("ger_pak40_pit", "Pak 40 pit", CAT.WEAPON_PITS, PITS + "Pak40", "PitPak40"),
    ("ger_flak37_pit", "Flak 37 pit", CAT.WEAPON_PITS, PITS + "Flak37", "PitFlak37"),
    ("ger_flak88_pit", "Flak 88 pit", CAT.WEAPON_PITS, PITS + "Flak88", "PitFlak88"),
    ("ger_mortar_pit", "Mortar pit", CAT.WEAPON_PITS, PITS + "Mortar", "PitMortar"),
    ("ger_lefh18_pit", "leFH 18 pit", CAT.WEAPON_PITS, PITS + "LeFH18", "PitLeFH18"),
    ("ger_sfh18_pit", "sFH 18 pit", CAT.WEAPON_PITS, PITS + "SFH18", "PitSFH18"),
    ("ger_b4_pit", "Captured B-4 pit", CAT.WEAPON_PITS, SOVIET_GUNS + "B4_203MM/Pit/Ger_BXP_CapturedB4Pit", "PitCapturedB4"),
    ("ger_flak37", "Flak 37 mm position", CAT.WEAPON_PITS, BXP + "Childs/37mmFlak/RTS_BP_BXP_37mmFlak", "Flak37"),
    ("ger_flak88", "Flak 88 position", CAT.WEAPON_PITS, BXP + "Childs/88mmFlak/RTS_BP_BXP_Flak88", "Flak88"),
    ("ger_pak38", "Pak 38 position", CAT.WEAPON_PITS, BXP + "Childs/Pak38/RTS_BP_BXP_Pak38", "Pak38"),
    ("ger_lefh105", "leFH 105 position", CAT.WEAPON_PITS, BXP + "Childs/LeFH105/RTS_BP_BXP_LeFH105mm", "LeFH150"),
    ("ger_rail_pak", "Railgun bunker", CAT.WEAPON_PITS, BXP + "GerPits/RailPakBunker/Ger_BXP_RailPakBunker", "RailPakBunker"),
    ("ger_flak_bunker", "Flak bunker", CAT.WEAPON_PITS, GER + "Bunkers/FlakBunker/Ger_BXP_FlakBunker", "FlakBunker"),
    ("ger_flakvierling_bunker", "Flakvierling bunker", CAT.WEAPON_PITS, GER + "Bunkers/FlakvierlingBunker/Ger_BXP_FlakvierlingBunker", "FlakvierlingBunker"),
    ("ger_flak88_bunker", "Flak 88 bunker", CAT.WEAPON_PITS, GER + "Bunkers/Flak88Bunker/Ger_BXP_Flak88Bunker", "Flak88Bunker"),
    ("ger_turret_bunker", "38(t) turret bunker", CAT.WEAPON_PITS, GER + "Bunkers/PZ38TTurretBunker/Ger_BXP_PZ38TTurretBunker", "PZ38TTurretBunker"),
    ("ger_bunker_37mm", "Concrete 37 mm bunker", CAT.WEAPON_PITS, GER + "CaptureBunkers/Ger_Bxp_CaptureBunker37mm", "CaptureBunker37mm"),
    ("ger_bunker_turret", "Concrete turret bunker", CAT.WEAPON_PITS, GER + "CaptureBunkers/Ger_Bxp_CaptureBunkerTurret", "CaptureBunkerTurret"),
    ("ger_barbed_wire", "Barbed wire", CAT.BARRIERS, FIELD + "Ger_BarbedWire_FieldConstruction", None),
    ("ger_hedgehog", "Tank hedgehog", CAT.BARRIERS, FIELD + "Ger_Hedgehog_FieldConstruction", None),
    ("ger_sandbag_wall", "Sandbag wall", CAT.BARRIERS, FIELD + "Ger_SandBagWall_FieldConstruction", None),
    ("ger_sandbag_flak", "Sandbag ring for guns", CAT.BARRIERS, FIELD + "Ger_FlakSandBagWall_FieldConstruction1", None),
    ("ger_bf109", "Bf 109", CAT.AIRCRAFT, AIRCRAFT + "GerAircraft/BF109/Ger_Aircraft_BF109", "Bf109"),
    ("ger_ho229", "Horten 229", CAT.AIRCRAFT, AIRCRAFT + "GerAircraft/HO229/Ger_Aircraft_Horten229", "Horten229"),
    ("ger_ju87", "Ju 87", CAT.AIRCRAFT, AIRCRAFT + "GerAircraft/JU_87VTO/Ger_Aircraft_StukaJu87", "Ju87"),
    ("ger_me410", "Me 410", CAT.AIRCRAFT, AIRCRAFT + "GerAircraft/ME410/Ger_Aircraft_ME4", "Me410"),
]

# German buildings are trucks that unfold, so each of these makes a building and a truck.
# id, building, truck Blueprint, mesh of the building, picture of both.
_NOMADIC = [
    ("barracks", "Barracks", "GerT1/OpelBlitz_Barracks/Ger_Barracks_Truck", "GerT1/OpelBlitz_Barracks/BuildingMeshes/SM_Ger_Barracks_BuildingMesh", "Barracks"),
    ("forge", "Light steel forge", "GerT1/Opel_LightForge/Ger_Forge_Truck", "GerT1/Opel_LightForge/BuildingMeshes/SM_Ger_Forge_BuildingMeshNew", "LightSteelForge"),
    ("mechanized_depot", "Mechanized depot", "GerT1/MechanizedDepot/Ger_MechanizedDepot_Truck", "GerT1/MechanizedDepot/BuildingMeshes/SM_MechanizedDepot_BuildingMesh", "MechanizedDepot"),
    ("medium_factory", "Medium tank factory", "GerT2/GerMedFactory/Ger_MedFactory_Truck", "GerT2/GerMedFactory/BuildingMeshes/SM_GerMedFactory_BuildingMesh", "MedTankFactory"),
    ("communication_center", "Communication centre", "GerT2/CommunicationsCenter/Ger_CommunicationCenter_Truck", "GerT2/CommunicationsCenter/BuildingMeshes/SM_CommunicationCenter_BuildingMesh", "CommunicationCenter"),
    ("armory", "Armoury", "GerT2/Armory/Ger_Armory_Truck", "GerT2/Armory/BuildingMesh/SM_Armory_BuildingMesh", "Armory"),
    ("airbase", "Airbase", "GerT2/AircraftBuilding/Ger_Airbase_Truck", "GerT2/AircraftBuilding/BuildingMeshes/SM_Ger_AircraftBuilding_BaseMesh", "Airbase"),
    ("experimental", "Experimental factory", "GerT3/Ger_Experimental_Truck", "GerT3/BuildingMeshes/SM_Experimental_BuildingMesh", "ExperimentalUnitsFactory"),
    ("refinery", "Refinery", "GerEco/OpelBlitz_Ref/Ger_Refinery_Truck", "GerEco/OpelBlitz_Ref/BuildingMeshes/SM_OpelRefinery_BuildingMesh", "Refinery"),
    ("metal_vault", "Metal vault", "GerEco/Opel_MetalVault/Ger_MetalVault_Truck", "GerEco/Opel_MetalVault/BuildingMeshes/SM_MetalDepot_BuildingMesh_Improved", "MetalVault"),
    ("gamma_facility", "Gamma facility", "GerEco/OpelBlitz_RadiationAbsorber/Ger_GammaFacility_Truck", "GerEco/OpelBlitz_RadiationAbsorber/BuildingMeshes/SM_Ger_GammaFacility_BuildingMesh", "GammaFacility"),
]

# id, label, piece, picture that exists already (None: T_WB_<ger or rus>_trench_<id>).
_TRENCHES = [
    ("straight_short", "Trench, 1.25 m", "STRAIGHT_125", "trench_straight"),
    ("straight_medium", "Trench, 2.5 m", "STRAIGHT_250_A", "trench_straight"),
    ("straight_long", "Trench, 5 m", "STRAIGHT_500_A", "trench_straight"),
    ("bend_15", "Trench, slight bend", "BEND_15", "trench_bend"),
    ("bend_30", "Trench, bend", "BEND_30", "trench_bend"),
    ("bend_45", "Trench, sharp bend", "BEND_45", "trench_bend"),
    ("corner", "Trench corner", "CORNER_90", None),
    ("tee", "Trench T junction", "TEE", None),
    ("cross", "Trench crossing", "CROSS", None),
    ("end", "Trench end", "END", "trench_end"),
]

# Vehicles that the forces of a mission do not offer: id, label, subtype, picture (None: T_WB_unit_<id>).
_MORE_VEHICLES = [
    ("ger_kubelwagen", "Kübelwagen", "Tank_Keubel", None),
    ("ger_kettenkrad", "Kettenkrad", "Tank_Kettenkrad", None),
    ("ger_sdkfz251", "Sd.Kfz. 251", "Tank_Sdkfz251_Transport", None),
    ("ger_sdkfz250_37", "250 37 mm", "Tank_Sdkfz250_37mm", None),
    ("ger_sdkfz140", "Sd.Kfz. 140", "Tank_Sdkfz_140", "LightTanks/T_Ger_LightTank_Sdkfz_140"),
    ("ger_wespe", "Wespe", "Tank_Wespe", None),
    ("ger_pzjager_laser", "Laser Panzerjäger", "Tank_PzJagerLaser", "LightTanks/T_Ger_LightTank_PzJager_Laser"),
    ("ger_pz1_harvester", "Panzer I harvester", "Tank_PzI_Harvester", "LightTanks/T_Ger_LightTank_Panzer1_Harvester"),
    ("ger_pz4_harvester", "Panzer IV harvester", "Tank_PzIV_Harvester", None),
    ("ger_pz4_70", "Panzer IV/70", "Tank_PzIV_70", None),
    ("ger_pz4_rockets", "Panzer IV rockets", "Tank_PZIV_Rockets", "MediumTanks/T_Ger_MediumTank_PZIV_Rockets"),
    ("ger_panther_d", "Panther D", "Tank_PantherD", None),
    ("ger_tiger_rail", "Tiger railgun", "Tank_TigerRail", "HeavyTanks/T_Ger_HeavyTank_Tiger1_Rail"),
    ("ger_jagdtiger", "Jagdtiger", "Tank_JagdTiger", None),
    ("ger_e25", "E 25", "Tank_E25", None),
    ("ger_e50", "E 50", "Tank_E50", None),
    ("ger_e75", "E 75", "Tank_E75", None),
    ("zil_ammo", "ZIL ammunition truck", "Tank_ZilAmmo", None),
    ("zil_fuel", "ZIL fuel truck", "Tank_ZilFuel", None),
    ("soviet_tanker", "Tanker truck", "Tank_SovietTanker", None),
    ("t34_harvester", "T-34 harvester", "Tank_T34_Harvester", None),
    ("is3_flame", "IS-3 flamethrower", "Tank_IS_3_Flame", None),
    ("isu130", "ISU-130", "Tank_ISU_130", None),
]

# Subtypes on wheels or half-tracks, and everything that only carries; the other vehicles are tanks.
_LIGHT_VEHICLES = {
    "Tank_Ba12", "Tank_Ba14", "Tank_BTR152A", "Tank_GAZMM_72K", "Tank_BM13", "Tank_Sdkfz250", "Tank_Sdkfz251_Mortar",
    "Tank_Sdkfz251_22", "Tank_Sdkfz_231", "Tank_Puma", "Tank_Sdkfz_7_Flakvierling", "Tank_Keubel", "Tank_Kettenkrad",
    "Tank_Sdkfz251_Transport", "Tank_Sdkfz250_37mm", "Tank_ZilAmmo", "Tank_ZilFuel", "Tank_SovietTanker", "Tank_PzI_Harvester",
    "Tank_PzIV_Harvester", "Tank_T34_Harvester",
}

_TEAM_WEAPONS = {
    "Squad_Rus_Maxim", "Squad_Rus_80mm_Mortar", "Squad_Rus_120mm_Mortar", "Squad_Rus_53K_45MM", "Squad_Rus_Zis_76MM",
    "Squad_Rus_BS3_100MM", "Squad_Rus_Bofors", "Squad_Ger_PaK38", "Squad_Ger_PaK40", "Squad_Ger_37mmFlak", "Squad_Ger_88mmFlak",
    "Squad_Ger_GrW42_80mm", "Squad_Ger_LefH18", "Squad_Ger_SFH18_150mm", "Squad_Ger_210MM_Morser",
}

# These keep the state in which they are placed: their construction needs a slot at a headquarters.
_WITHOUT_CONSTRUCTION = {"enemy_repair_post", "ger_repair_post"}

_SOVIET_IDS = {row[0] for row in _SOVIET}

# Rows in the form of wb_catalog_build.ENTRIES; everything here keeps its size, because the gameplay depends on it.
ROWS = [(*row[:4], "f") for row in _SOVIET + _GERMAN]


def _find_picture(row):
    picture = row[4] if len(row) > 4 else None
    if picture is None:
        return None
    folder = "Ger/Aircraft/T_Ger_Aircraft_" if row[2] == CAT.AIRCRAFT else BXP_PICTURES
    return PICTURES + folder + picture


# Full paths of the pictures that the game has already.
GAME_PICTURES = {row[0]: _find_picture(row) for row in _GERMAN if _find_picture(row)}


def finish_entry(entry, entry_id):
    """Adds what only things with an owner have to an entry that was made from one of the ROWS; does nothing for others."""
    if entry_id not in {row[0] for row in ROWS}:
        return
    is_soviet = entry_id in _SOVIET_IDS
    entry.set_editor_property("army", unreal.WorldBuilderArmy.SOVIET if is_soviet else unreal.WorldBuilderArmy.GERMAN)
    entry.set_editor_property("skips_construction", entry_id in _WITHOUT_CONSTRUCTION)
    if entry_id in GAME_PICTURES:
        _set_icon(entry, unreal.load_asset(GAME_PICTURES[entry_id]))


def _set_icon(entry, picture):
    if picture is None:
        unreal.log_warning(f"{entry.get_editor_property('id')}: no picture")
        return
    entry.set_editor_property("icon", picture)


def _make_entry(entry_id, name, category, actor_class, army, picture):
    entry = unreal.WorldBuilderCatalogEntry()
    entry.set_editor_property("id", entry_id)
    entry.set_editor_property("display_name", name)
    entry.set_editor_property("category", category)
    entry.set_editor_property("actor_class", actor_class)
    entry.set_editor_property("can_scale", False)
    entry.set_editor_property("army", army)
    _set_icon(entry, picture)
    return entry


def _make_nomadic(entry_id, name, truck, mesh, picture):
    german = unreal.WorldBuilderArmy.GERMAN
    folder = PICTURES + "Ger/Ger_Buildings/Nomadic/"
    truck_class = unreal.EditorAssetLibrary.load_blueprint_class(TRUCKS + truck)
    building = _make_entry(f"ger_building_{entry_id}", name, CAT.ENEMY_BUILDINGS, truck_class, german,
                           unreal.load_asset(f"{folder}T_Ger_Nomadic_{picture}"))
    building.set_editor_property("model_mesh", unreal.load_asset(TRUCKS + mesh))
    packed = _make_entry(f"ger_truck_{entry_id}", f"{name} truck", CAT.VEHICLES, truck_class, german,
                         unreal.load_asset(f"{folder}T_Ger_NomadicTruck_{picture}"))
    return [building, packed]


def _make_trenches(find_icon):
    entries = []
    trench_class = unreal.load_class(None, TRENCH_CLASS)
    for prefix, label, army, kit in (("ger", "", unreal.WorldBuilderArmy.GERMAN, unreal.FieldTrenchKit.GERMAN),
                                     ("rus", " (logs)", unreal.WorldBuilderArmy.SOVIET, unreal.FieldTrenchKit.SOVIET)):
        for entry_id, name, piece, picture in _TRENCHES:
            icon = find_icon(picture or f"{prefix}_trench_{entry_id}")
            entry = _make_entry(f"{prefix}_trench_{entry_id}", name + label, CAT.TRENCHES, trench_class, army, icon)
            entry.set_editor_property("trench_piece", getattr(unreal.FieldTrenchPiece, piece))
            entry.set_editor_property("trench_kit", kit)
            entries.append(entry)
    return entries


def _get_unit_category(kind, subtype):
    if kind == "Squad":
        return CAT.TEAM_WEAPONS if subtype in _TEAM_WEAPONS else CAT.INFANTRY
    return CAT.VEHICLES if subtype in _LIGHT_VEHICLES else CAT.TANKS


def list_units(units, player_units):
    """All vehicles and squads as id, name, kind, subtype and picture; the picture is None for those without one in the game."""
    rows = [(*row, None) for row in units] + list(player_units)
    return rows + [(unit_id, name, "Vehicle", subtype, picture) for unit_id, name, subtype, picture in _MORE_VEHICLES]


def list_units_without_picture():
    """For wb_catalog_build.write_unit_models(), in the form of its UNITS."""
    return [(unit_id, name, "Vehicle", subtype) for unit_id, name, subtype, picture in _MORE_VEHICLES if picture is None]


def _make_units(rows, spawnable, find_unit_icon):
    entries = []
    for unit_id, name, kind, subtype, picture in rows:
        if subtype not in spawnable:
            unreal.log_warning(f"unit {unit_id}: the spawner has no class for {subtype}")
            continue
        is_german = unit_id.startswith("ger_")
        army = unreal.WorldBuilderArmy.GERMAN if is_german else unreal.WorldBuilderArmy.SOVIET
        icon = unreal.load_asset(f"{PICTURES}Ger/{picture}") if picture else find_unit_icon(unit_id)
        entries.append(_make_entry(f"unit_{unit_id}", name, _get_unit_category(kind, subtype), spawnable[subtype], army, icon))
    return entries


def make_entries(units, player_units, spawnable, find_icon, find_unit_icon):
    """The entries that are not one Blueprint with one id: German buildings and their trucks, trenches, vehicles and squads."""
    entries = [entry for row in _NOMADIC for entry in _make_nomadic(*row)]
    entries += _make_trenches(find_icon)
    entries += _make_units(list_units(units, player_units), spawnable, find_unit_icon)
    return entries


def audit(units, player_units, spawnable):
    """Reports what make_entries() would miss, without making anything."""
    problems = []
    for entry_id, _, truck, mesh, _ in _NOMADIC:
        if unreal.EditorAssetLibrary.load_blueprint_class(TRUCKS + truck) is None:
            problems.append(f"{entry_id}: missing truck {truck}")
        if not unreal.EditorAssetLibrary.does_asset_exist(TRUCKS + mesh):
            problems.append(f"{entry_id}: missing mesh {mesh}")
    for unit_id, _, _, subtype, _ in list_units(units, player_units):
        if subtype not in spawnable:
            problems.append(f"unit {unit_id}: the spawner has no class for {subtype}")
    for entry_id, picture in GAME_PICTURES.items():
        if not unreal.EditorAssetLibrary.does_asset_exist(picture):
            problems.append(f"{entry_id}: missing picture {picture}")
    if unreal.load_class(None, TRENCH_CLASS) is None:
        problems.append("missing trench class")
    return problems

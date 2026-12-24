"""Where the team colour band sits on every Soviet building (owner's pick 2026-12-23: design B "Band", 60 % thinner).
Heights are cm above the ground the building stands on; the scripts convert them to each mesh's own space.
A band covers only the listed material slots, so sandbags, armour plates, glass, slogans and gauges stay free.
Entry: Blueprint -> [(component, (bottom, top), pin width, (slots,), gap)].
gap = (half width along X, nearest |Y|, farthest |Y|) of a box the band leaves free (the barracks' slogan plaque)."""
LOW, TALL = 3.5, 6.0  # dark line above and below the band: low buildings, tall buildings
B = "BuildingMeshComponent"
PLAQUE = (150.0, 170.0, 255.0)


def one(band, slots, pin=LOW, gap=None):
    return [(B, band, pin, slots, gap)]


WALL = one((195, 215), (0,))
LONG_BUNKER = one((215, 235), (0, 1))
DOME = one((308, 332), (0,))
G2 = one((1302, 1358), (2,), TALL) + [("SovRef_SM_SovRef_G2_AnnexStorage", (1302, 1358), TALL, (0,), None),
                                     ("SovRef_SM_SovRef_G2_CranePlatform", (195, 215), LOW, (0,), None)]
BUILDINGS = {
    "Rus_Building_Barracks": one((201, 229), (0,), LOW, PLAQUE),
    "Rus_Building_CoolingTowers": one((927, 963), (0,), TALL),
    "Rus_Building_CoolingTowers_Soviet": one((927, 963), (0,), TALL),
    "Rus_Building_Factory": one((433, 477), (0, 2), TALL),
    "Rus_Building_PlatformFactory": one((300, 336), (0, 1), TALL),
    "Rus_Building_ResearchCenter": one((345, 381), (0, 3), TALL),
    "Rus_Building_AirControlTower": one((1560, 1616), (0,), TALL),
    "Rus_Bxp_AirDropField": one((1560, 1616), (0,), TALL),
    "Rus_Building_AssemblyYard": one((385, 405), (0,)),
    "Rus_Building_AdminBunker": one((195, 215), (0,)),
    "Rus_Building_LargeTent": one((165, 185), (0,)),
    "Rus_Building_LargeTent_Soviet": one((165, 185), (0,)),
    "Rus_Building_FuelStorage": one((195, 215), (0,)),
    "Rus_Building_FuelStorage2": one((195, 215), (0,)),
    "Rus_Building_FuelStorageTank": one((195, 215), (0,)),
    "Rus_Building_FuelStorageTankSmall": one((195, 215), (0,)),
    "Rus_Bxp_ContainerHut": one((195, 215), (0,)),
    "Rus_Building_SovietRefinery_A1": one((195, 215), (4,)),
    "Rus_Building_SovietRefinery_G2": G2,
    "Rus_Bxp_ConstructionCrane": [("Crane", (120, 140), LOW, (0,), None)],  # its base mesh: MESHES
    "Rus_BXP_DomeBunker": DOME, "Rus_BXP_DomeBunkerGarrison": DOME,
    "Rus_BXP_LongCamoBunker": LONG_BUNKER, "Rus_BXP_FuelDepot": LONG_BUNKER,
    "Rus_BXP_MGBunker": one((165, 185), (0, 1)),
    "Rus_BXP_MGBunkerOneCamoed": one((195, 215), (0, 1)),
    "Rus_BXP_AutoCnBunker": one((195, 215), (0, 1)),
    "Rus_BXP_Bunker02_ZIS": one((195, 215), (0,)),
    "Rus_BXP_Bunker05": one((195, 215), (1,)),
    "Rus_BXP_RusBunker03": one((195, 215), (0, 2)),
    "Rus_BXP_RusBunker03_Soviet": one((195, 215), (0, 2)),
    "Rus_BXP_MegaBunker_1": one((195, 215), (0,)),
    "Rus_BXP_MegaBunker_2": one((195, 215), (0,)),
    "Rus_BXP_WeaponPlatform": one((195, 215), (0,)),
    "Rus_BXP_GuardTower": one((660, 700), (0, 1, 2), TALL),
    "Rus_BXP_GuardTowerBT-7": one((660, 700), (0, 1, 2), TALL),
    "Rus_BXP_GuardTowerMG": one((790, 826), (2,), TALL),
    "Rus_BXP_GuardTowerMG_Soviet": one((790, 826), (2,), TALL),
    "Rus_BXP_LargeGuardTower": one((1070, 1106), (2,), TALL),
    "Rus_Building_GateWired": WALL, "Rus_Building_Wall": WALL, "Rus_Building_WallFlag": WALL,
    "Rus_Building_WallHalf": WALL, "Rus_Building_WallQuarter": WALL, "Rus_Building_WallInnerCorner": WALL,
    "Rus_Building_WallLeftConnection": WALL, "Rus_Building_WallLeftConnection_Flag": WALL,
    "Rus_Building_WallRightConnection": WALL, "Rus_Building_WallRightConnection_Flag": WALL,
}
# Children that look exactly like their parent: they inherit its materials, and are only checked.
SAME_AS_PARENT = {
    "Rus_Building_Barracks_Concrete": "Rus_Building_Barracks",
    "Rus_Building_CoolingTowers_Concrete": "Rus_Building_CoolingTowers",
    "Rus_Building_Factory_Concrete": "Rus_Building_Factory",
    "Rus_Building_ResearchCenter_Concrete": "Rus_Building_ResearchCenter",
    "Rus_Bxp_AirDropField_Concrete": "Rus_Bxp_AirDropField",
    "Rus_Building_AssemblyYard_Concrete": "Rus_Building_AssemblyYard",
    "Rus_Building_SovietRefinery_G2_Concrete": "Rus_Building_SovietRefinery_G2",
    "Rus_Bxp_ConstructionCrane_Concrete": "Rus_Bxp_ConstructionCrane",
    "Rus_BXP_LongCamoBunker_FuelDepot": "Rus_BXP_LongCamoBunker",
    "Rus_BXP_GuardTowerMG_Soviet_Propaganda": "Rus_BXP_GuardTowerMG_Soviet",
}
# The HQ is the German Light Forge's mesh in Soviet dress. Only Rus_HQ_Truck's own components are changed; it gets its
# colour as a vehicle (ATankMaster), not through bShowPlayerTeamColor. Its mesh arrives at run time, so the slot
# materials are written out here: 2 = brick hall, 5 = sheet metal.
HQ = "Rus_HQ_Truck"
HQ_BAND = (328, 382)  # 54 cm, 1.5 x the first version (owner, 2026-12-23: only the band, "a bit larger")
# The sheet metal's camouflage would take the team colour in large patches. Strength 0 keeps its own paint; it is set on
# the HQ's own band copy and on its own copy of the Forge's deploy animation, so nobody else's camouflage changes.
HQ_KEEP_CAMO = {5: {"TC_Strength": 0.0}}
_DEPLOY = "/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/NomadicDeploy/LightForge/"
HQ_DEPLOY = {"data": (_DEPLOY + "DA_LightForge_Deploy", "DA_RusHQ_Deploy"), "mesh": (_DEPLOY + "SM_LightForge_Deploy", "SM_RusHQ_Deploy"),
             "materials": {5: (_DEPLOY + "MI_LightForge_Deploy_05", "MI_RusHQ_Deploy_05", {"TC_Strength": 0.0})}}
HQ_MESH_SLOTS = (2, 5)
HQ_COMPONENTS = [("HQ_CamoNetHall", HQ_BAND, TALL, (0, 1), None), ("HQ_CamoNetYard", HQ_BAND, TALL, (0, 1), None),
                 ("HQ_RoofDeckLegNegY", HQ_BAND, TALL, (0,), None), ("HQ_RoofDeckLegPosY", HQ_BAND, TALL, (0,), None)]
# Meshes that carry the band as their own default material. The construction crane swaps to this base mesh when it is
# finished and drops the Blueprint's slot materials, because its template shows another mesh. Nothing else uses the mesh.
MESHES = {"/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/ConstructionCrane/Meshes/SM_RusConstructionCrane_Base":
          (0, "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/Materials/MI_SovietConcrete", (120, 140), LOW,
           "Rus_Bxp_ConstructionCrane")}

# Data for ue_import.py and place.py: materials, collision and Blueprints of the Paris Seine package.
import re as _re
_lib = open("D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisSeine/ps_lib.py").read()
MATS = eval(_re.search(r"^MATS = (\{.*?^\})", _lib, _re.S | _re.M).group(1))      # one table for the previews and the game
LOD_SCREEN = (0.45, 0.16)
NO_COLLISION = {"SM_PSeine_BirHakeim_Viaduct"}      # sludge sheets have no hulls, so they get none either
PROFILES = {"SM_PSeine_BirHakeim_Deck": "GroundNoBuilding", "SM_PSeine_Concorde_Deck": "GroundNoBuilding"}
# units walk on these: they must block the Landscape trace channel
PROFILES.update({"SM_PSeine_" + n: "GroundNoBuilding" for n in (
    "Quay_Plain", "Quay_A", "Quay_B", "Quay_C", "Quay_Broken", "Quay_Short", "Quay_End", "Stairs_A", "Stairs_B",
    "Strip_Duck", "Strip_Planks", "Strip_Rubble", "Strip_Mixed")})
CAR = "/Game/RTS_Survival/Blueprints/Environment/Props/OldCars/Meshes/"
T34 = "/Game/RTS_Survival/Blueprints/Environment/FrozenLake/BurntConvoy/Meshes/SM_FL_ConvoyC_T34_1"
BPS = {
    "BP_ParisSeine_BirHakeim": [
        ("Deck", "SM_PSeine_BirHakeim_Deck", (0, 0, 0), (0, 0, 0), "GroundNoBuilding", True),
        ("Structure", "SM_PSeine_BirHakeim_Structure", (0, 0, 0), (0, 0, 0), "BlockAll", True),
        ("Viaduct", "SM_PSeine_BirHakeim_Viaduct", (0, 0, 0), (0, 0, 0), "NoCollision", False),
    ],
    "BP_ParisSeine_Concorde": [
        ("Deck", "SM_PSeine_Concorde_Deck", (0, 0, 0), (0, 0, 0), "GroundNoBuilding", True),
        ("Structure", "SM_PSeine_Concorde_Structure", (0, 0, 0), (0, 0, 0), "BlockAll", True),
        ("WreckT34", T34, (1440, 470, -425), (-24, 78, 14), "BlockAll", False),          # fell through the broken arch
        ("WreckSedan", CAR + "SM_OldCar_Sedan_Wreck", (-2650, -226, 9), (0, 3, 0), "BlockAll", True),
        ("WreckLimousine", CAR + "SM_OldCar_Limousine_Wreck", (3080, 222, 9), (0, 176, 0), "BlockAll", True),
        ("WreckVan", CAR + "SM_OldCar_PanelVan_Wreck", (-1420, 640, -430), (-18, 100, 62), "BlockAll", False),
    ],
}

# Data for ue_import.py and wr_layout.py: materials, collision profiles and Blueprints of the River package. Read with exec().
import json as _json
import re as _re
SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawRiver/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/River"
OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/river/"
MATS = eval(_re.search(r"^MATS = (\{.*?^\})", open(SRC + "wr_lib.py").read(), _re.S | _re.M).group(1))      # one table for previews and game
MESHES = _json.load(open(SRC + "meshes.json"))
SM = "SM_WAR_RIV_"
LOD_SCREEN = (0.40, 0.14)
# units stand on these: they must block the Landscape trace channel
PROFILES = {SM + n: "GroundNoBuilding" for n in ("PragaFord", "RaftChain", "BargeBridge_Deck", "PontoonWreck", "CzerniakowFord", "Slipway_N", "Slipway_M", "Slipway_S",
                                                 "Quay_A", "Quay_B", "Quay_C", "Quay_D", "Quay_E")}
_SHIPS = ("Steamer", "Barge_Sand", "Barge_Broken", "Tug", "Lighter", "RibWreck")
_SLUDGE = _json.load(open(OUT + "sludge_pivots.json"))
# (component, mesh, location, rotation (pitch, yaw, roll), profile, affects nav, casts shadow)
def _one(mesh, profile="BlockAll", nav=True):
    return [("Mesh", SM + mesh, (0, 0, 0), (0, 0, 0), profile, nav, True)]
BPS = {
    "BP_WAR_PragaFord": _one("PragaFord", "GroundNoBuilding"),
    "BP_WAR_RaftChain": _one("RaftChain", "GroundNoBuilding"),
    "BP_WAR_BargeBridge": [("Deck", SM + "BargeBridge_Deck", (0, 0, 0), (0, 0, 0), "GroundNoBuilding", True, True), ("Hulls", SM + "BargeBridge_Hulls", (0, 0, 0), (0, 0, 0), "BlockAll", True, True)],
    "BP_WAR_PontoonWreck": _one("PontoonWreck", "GroundNoBuilding"),
    "BP_WAR_CzerniakowFord": _one("CzerniakowFord", "GroundNoBuilding"),
    "BP_WAR_Slipway_N": _one("Slipway_N", "GroundNoBuilding"), "BP_WAR_Slipway_M": _one("Slipway_M", "GroundNoBuilding"), "BP_WAR_Slipway_S": _one("Slipway_S", "GroundNoBuilding"),
    "BP_WAR_Pier_Kierbedz": _one("Pier_Kierbedz"), "BP_WAR_Pier_Poniatowski": _one("Pier_Poniatowski"),
    "BP_WAR_Span_Kierbedz": _one("Span_Kierbedz"), "BP_WAR_Span_Poniatowski": _one("Span_Poniatowski"),
    "BP_WAR_Sludge": [("Sheet_" + n[len(SM + "Sludge_"):], n, tuple(p), (0, 0, 0), "NoCollision", False, False) for n, p in sorted(_SLUDGE.items())],
    "BP_WAR_BerlingBoats": [("Boat_1", SM + "AssaultBoat_A", (0, 0, 0), (0, 62, 0), "NoCollision", False, True), ("Boat_2", SM + "AssaultBoat_B", (330, 250, 0), (0, 78, 0), "NoCollision", False, True),
                            ("Boat_3", SM + "AssaultBoat_C", (-420, -180, 0), (0, 48, 0), "NoCollision", False, True), ("Boat_4", SM + "AssaultBoat_B", (90, -480, 0), (0, 250, 0), "NoCollision", False, True),
                            ("OarHelmet", SM + "OarHelmet", (-110, 330, 0), (0, 0, 0), "NoCollision", False, True)],
}
# ships that take shell holes: health, damage reduction, hole radius per mm calibre, largest hole, share of the height that sinks when dead, debris on death
SHIPS = {
    "Steamer": (16000, 20, 1.15, 210, .13, 60), "Barge_Sand": (5000, 15, 1.0, 150, .18, 26), "Barge_Broken": (5000, 15, 1.0, 150, .18, 26),
    "Tug": (6000, 15, 1.0, 150, .16, 30), "Lighter": (3500, 15, 1.0, 130, .18, 20), "RibWreck": (1800, 8, .9, 110, .22, 18),
}

"""2026-12-06 armour QA: applies the plate and aim-point fixes the what-if audit proved (whatif_fix2.txt). The Pz IV
Rocket and H StandardPlus values differ from that file but cover the same turret region (see the comments below), and
the final audit run verified them.

Run headless (no GPU, UECP script bridge must load), with the uassets backed up first:
  UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script="<this> <result.txt> [<name> ...]" -nullrhi
Optional names (for example Ger_Vehicle_PanzerIV_G_NavArea) limit the run to those Blueprints.
Each Blueprint is compiled after its edits and saved only when the compile reports no errors.
"""
import json
import sys

import unreal

ROOT = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
SU85 = ROOT + "Rus_Medium/SU85/Rus_Vehicle_Su85"
SU85_SOVIET = ROOT + "Rus_Medium/SU85/Rus_Vehicle_Su85_Soviet"
SU122 = ROOT + "Rus_Medium/Su122/Rus_Vehicle_Su122"
STUG = ROOT + "Ger_Medium/Stug/Ger_Vehicle_StugIII"
PZ4 = ROOT + "Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_"
JAGDPANZER = ROOT + "Ger_Medium/JagdPanzerIV70/Ger_Vehicle_JagdPanzerIV70"

# Casemate SU aim points: the old ones sat below the hull's weapon collision, so shells flew through.
SU_AIM = ("0,0,150", "0,25,140", "100,0,135")
# The casemate Turret_Front box (scale X 4) reached past the rear casemate; it now stops short of it.
SU_TURRET_FRONT_MIN = "-21,-32,-32"
# Pz IV turret: the Turret_Front slab ended in front of the turret face; it now reaches forward onto it.
PZ4_TURRET_FRONT_MAX = "70,32,32"
PZ4_PANZER_IV_TURRET_FRONT_BOX = "6A0EF8DE4B4FA8B66FF6768E2256164E"

# (blueprint, graph, node id, pin, value)
EDITS = {
    SU85: [
        ("UserConstructionScript", "06EA8D3B436CFDFA1DB5B593674DB7DB", "[0]", SU_AIM[0]),
        ("UserConstructionScript", "06EA8D3B436CFDFA1DB5B593674DB7DB", "[1]", SU_AIM[1]),
        ("UserConstructionScript", "06EA8D3B436CFDFA1DB5B593674DB7DB", "[2]", SU_AIM[2]),
        ("SetupArmor", "6162F1244A326B4899BF31966FD999E5", "Min", SU_TURRET_FRONT_MIN),
    ],
    SU85_SOVIET: [
        ("SetupArmor", "n34", "Min", SU_TURRET_FRONT_MIN),
    ],
    SU122: [
        ("UserConstructionScript", "5EF6589049EB11055D133797FB6D002A", "[0]", SU_AIM[0]),
        ("UserConstructionScript", "5EF6589049EB11055D133797FB6D002A", "[1]", SU_AIM[1]),
        ("UserConstructionScript", "5EF6589049EB11055D133797FB6D002A", "[2]", SU_AIM[2]),
        ("SetupArmor", "D9655413403C2241E3BF269F5DC9C81F", "Min", SU_TURRET_FRONT_MIN),
    ],
    STUG: [
        # Plate_Front reaches the nose.
        ("SetupArmor", "61DF9D664B71880F438A8ABE1B9DE83D", "Max", "60,32,32"),
        # The lower nose plate was typed as the left side.
        ("SetupArmor", "167DB0AF4F2968F9EAB4928BD4751565", "ArmorType", "Plate_FrontLowerGlacis"),
    ],
    PZ4 + "F1": [("SetupArmor", PZ4_PANZER_IV_TURRET_FRONT_BOX, "Max", PZ4_TURRET_FRONT_MAX)],
    PZ4 + "G": [("SetupArmor", PZ4_PANZER_IV_TURRET_FRONT_BOX, "Max", PZ4_TURRET_FRONT_MAX)],
    PZ4 + "G_NavArea": [("SetupArmor", "745C5AF24E1D8F83E49FF486AD868767", "Max", PZ4_TURRET_FRONT_MAX)],
    PZ4 + "H": [("SetupArmor", PZ4_PANZER_IV_TURRET_FRONT_BOX, "Max", PZ4_TURRET_FRONT_MAX)],
    # Same coverage as the box edit above (mesh X 34..99.5); this graph's box is shared through knots.
    PZ4 + "H_StandardPlus": [
        ("SetupArmor", "sat_TurretFront_t", "Location", "66.75,0,28"),
        ("SetupArmor", "sat_TurretFront_t", "Scale", "1.01,4,1.5"),
    ],
    # Covers X 46.7..88 (the face is at ~82); the what-if used location X 80 with the same front edge.
    PZ4 + "Rocket": [("SetupArmor", "BD6E49574AB4DBB99D98C396EEEE5C47", "Max", "133,32,32")],
    # Pz III J turret on the rear mount; its box node is shared by four plates, so the slab moves.
    PZ4 + "G_DoubleTurret": [("SetupArmor", "sar_TurretFront_t", "Location", "90,0,28")],
    JAGDPANZER: [
        ("UserConstructionScript", "335CDF6D47B9CCDFBC8A3D9C13B35786", "[0]", "0,0,110"),
        ("UserConstructionScript", "335CDF6D47B9CCDFBC8A3D9C13B35786", "[1]", "25,0,115"),
        ("UserConstructionScript", "335CDF6D47B9CCDFBC8A3D9C13B35786", "[2]", "100,0,100"),
    ],
}

ORDER = [SU85, SU85_SOVIET, SU122, STUG, PZ4 + "F1", PZ4 + "G", PZ4 + "H", PZ4 + "H_StandardPlus", PZ4 + "Rocket",
         PZ4 + "G_DoubleTurret", JAGDPANZER, PZ4 + "G_NavArea"]


def uecp(action, category="blueprint", **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    try:
        return json.loads(raw, strict=False)
    except ValueError:
        return {"raw": raw}


def main(argv):
    lines = []
    only = set(argv[1:])
    for blueprint in ORDER:
        name = blueprint.split("/")[-1]
        if only and name not in only:
            continue
        all_ok = True
        for graph, node_id, pin, value in EDITS[blueprint]:
            result = uecp("set_pin_default", blueprint_path=blueprint, graph_name=graph, node_id=node_id,
                          pin_name=pin, value=value)
            ok = isinstance(result, dict) and result.get("ok", True) is not False and "error" not in result
            all_ok = all_ok and ok
            lines.append("%s set %s.%s.%s=%s -> %s" % (name, graph, node_id[:12], pin, value, json.dumps(result)[:300]))
        compiled = uecp("compile_blueprint", blueprint_path=blueprint)
        errors = compiled.get("error_count", compiled.get("errors")) if isinstance(compiled, dict) else "?"
        lines.append("%s compile -> %s" % (name, json.dumps(compiled)[:400]))
        if not all_ok or errors not in (0, None, []):
            lines.append("%s NOT SAVED (edit failed or compile errors)" % name)
            continue
        lines.append("%s saved=%s" % (name, unreal.EditorAssetLibrary.save_asset(blueprint, False)))
    with open(argv[0], "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")


main(sys.argv[1:])

"""2026-12-06 armour QA round 2 (owner picks): applies what whatif_round2.txt proved.

- SU-85 Soviet: two Turret_Front 50 glacis slabs left and right of the mantlet, so front-corner hits on the add-on
  skirts read front armour.
- SU-100 and SU-100 Soviet: the casemate Turret_Front box stops short of the rear plate (as the SU-85 fix).
- StuG III: left side plate equal to the right side (Plate_SideLeft 50); a small front plate on the left casemate step.
- Pz IV F1 Assault: a 30 mm Turret_Front plate along the sloped compartment front; the side/rear box now covers the
  whole compartment.
- Pz IV Rocket: the lower nose plate takes the F1 hull values (same hull mesh); both variants call this SetupArmor.
- Incendiary Salvo and Radixite Hail: Turret_Front 30 boxes on the upper launcher-rack fronts.

Run headless (no GPU, UECP script bridge must load), with the uassets backed up first:
  UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script="<this> <result.txt> [<name> ...]" -nullrhi
Optional names limit the run to those Blueprints. Each Blueprint is compiled after its edits and saved only when every
edit succeeded and the compile reports no errors.
"""
import json
import sys

import unreal

ROOT = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
SU85_SOVIET = ROOT + "Rus_Medium/SU85/Rus_Vehicle_Su85_Soviet"
SU100 = ROOT + "Rus_Medium/Su100/Rus_Vehicle_Su100"
SU100_SOVIET = ROOT + "Rus_Medium/Su100/Rus_Vehicle_Su100_Soviet"
STUG = ROOT + "Ger_Medium/Stug/Ger_Vehicle_StugIII"
PZ4 = ROOT + "Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_"

GRAPH = "SetupArmor"
SU_TURRET_FRONT_MIN = "-21,-32,-32"


def transform_text(location, rotation_pyr):
    """Pin default of an FTransform: location | pitch,yaw,roll | unit scale (promoted plate)."""
    return "%s|%s|1.000000,1.000000,1.000000" % (
        ",".join("%f" % value for value in location), ",".join("%f" % value for value in rotation_pyr))


def box_text(box_min, box_max):
    return "(Min=(X=%f,Y=%f,Z=%f),Max=(X=%f,Y=%f,Z=%f),IsValid=True)" % (tuple(box_min) + tuple(box_max))


def plate(tag, array_node, array_pin, armour_type, armour, location, rotation_pyr, box_min, box_max):
    """A new Make ArmorSettings node wired into a Make Array pin (a new pin when the index is past the last one)."""
    return ("add", tag, array_node, array_pin, {
        "ArmorBoxTransform": transform_text(location, rotation_pyr),
        "ArmorBox": box_text(box_min, box_max),
        "ArmorValue": "%f" % armour,
        "ArmorType": armour_type,
        "AddOnArmorValue": "0.000000",
    })


# Glacis plane of the SU-85 Soviet hull mesh: pitch 52.1 through mesh (147.7, 0, 86.3).
SU85_GLACIS = ((147.7, 0.0, 86.3), (52.1, 0.0, 0.0))

EDITS = {
    SU85_SOVIET: [
        plate("qa_GlacisLeft_s", "n7", "[8]", "Turret_Front", 50, SU85_GLACIS[0], SU85_GLACIS[1],
              (-20, -178, -120), (10, -79, 155)),
        plate("qa_GlacisRight_s", "n7", "[9]", "Turret_Front", 50, SU85_GLACIS[0], SU85_GLACIS[1],
              (-20, 79, -120), (10, 178, 155)),
    ],
    SU100: [("set", "757400024B58568480B52A910E43FFA8", "Min", SU_TURRET_FRONT_MIN)],
    SU100_SOVIET: [("set", "n34", "Min", SU_TURRET_FRONT_MIN)],
    STUG: [
        ("set", "C8CE0241447A6B1A8B78ED9604519071", "ArmorType", "Plate_SideLeft"),
        ("set", "C8CE0241447A6B1A8B78ED9604519071", "ArmorValue", "50.000000"),
        plate("qa_CasemateStepLeft_s", "90A0B7B7455262F5931557A50439CE9E", "[10]", "Turret_Front", 50,
              (-46.07, -96, 194), (0, 0, 0), (-10, -10, -12), (10, 10, 12)),
    ],
    PZ4 + "F1_Assault": [
        ("set", "asa_box", "Min", "-130,-122,-56"),
        ("set", "asa_box", "Max", "175,122,52"),
        plate("qa_CompartmentFront_s", "asa_arr", "[1]", "Turret_Front", 30,
              (76, -2, 227), (44, 0, 0), (-15, -120, -65), (20, 120, 55)),
    ],
    # The transform read three SetupArmor locals; literals replace them (UECP cannot set a local's default).
    PZ4 + "Rocket": [
        ("disconnect", "AD4F9A2E44BC23CA1EF91CB294CDF4BD", "Location"),
        ("disconnect", "AD4F9A2E44BC23CA1EF91CB294CDF4BD", "Rotation"),
        ("disconnect", "AD4F9A2E44BC23CA1EF91CB294CDF4BD", "Scale"),
        ("set", "AD4F9A2E44BC23CA1EF91CB294CDF4BD", "Location", "225,0,55"),
        ("set", "AD4F9A2E44BC23CA1EF91CB294CDF4BD", "Rotation", "64,0,0"),
        ("set", "AD4F9A2E44BC23CA1EF91CB294CDF4BD", "Scale", "2,5.5,1.5"),
    ],
    PZ4 + "Rocket_IncendiarySalvo": [
        plate("qa_RackFront_s", "ta_arr", "[2]", "Turret_Front", 30,
              (24, -2, 177.5), (0, 0, 0), (-15, -118, -28.5), (15, 118, 28.5)),
    ],
    # Same transform as the tilted rack side plates (PackLeft / PackRight); the slab is the racks' front 22 cm.
    PZ4 + "Rocket_RadixiteHail": [
        plate("qa_RackFront_s", "ta_arr", "[4]", "Turret_Front", 30,
              (-3.9, 0, 90.9), (35, 0, 0), (40, -105, -50), (62, 105, 50)),
    ],
}

ORDER = [SU85_SOVIET, SU100, SU100_SOVIET, STUG, PZ4 + "F1_Assault", PZ4 + "Rocket", PZ4 + "Rocket_IncendiarySalvo",
         PZ4 + "Rocket_RadixiteHail"]


def uecp(action, category="blueprint", **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    try:
        return json.loads(raw, strict=False)
    except ValueError:
        return {"raw": raw}


def succeeded(result):
    return isinstance(result, dict) and result.get("ok", True) is not False and "error" not in result


def node_position(blueprint, node_id):
    graph = uecp("get_blueprint_graph", blueprint_path=blueprint, graph_name=GRAPH, detail="full")
    for node in graph.get("nodes", []):
        if node["id"] == node_id:
            position = node.get("position", {})
            return position.get("x", 0), position.get("y", 0)
    return 0, 0


def apply_edit(blueprint, edit, new_plate_count):
    kind = edit[0]
    if kind == "set":
        _, node_id, pin, value = edit
        return [uecp("set_pin_default", blueprint_path=blueprint, graph_name=GRAPH, node_id=node_id, pin_name=pin,
                     value=value)]
    if kind == "disconnect":
        _, node_id, pin = edit
        return [uecp("disconnect_pins", blueprint_path=blueprint, graph_name=GRAPH, node_id=node_id, pin_name=pin,
                     disconnect_all=True)]
    _, tag, array_node, array_pin, pins = edit
    array_x, array_y = node_position(blueprint, array_node)
    results = [uecp("place_node", blueprint_path=blueprint, graph_name=GRAPH, handle="k2.Make ArmorSettings", id=tag,
                    x=array_x - 420, y=array_y + 260 + 220 * new_plate_count)]
    for pin, value in pins.items():
        results.append(uecp("set_pin_default", blueprint_path=blueprint, graph_name=GRAPH, node_id=tag, pin_name=pin,
                            value=value))
    results.append(uecp("connect_pins", blueprint_path=blueprint, graph_name=GRAPH, from_node=tag,
                        from_pin="ArmorSettings", to_node=array_node, to_pin=array_pin))
    return results


def main(argv):
    lines = []
    only = set(argv[1:])
    for blueprint in ORDER:
        name = blueprint.split("/")[-1]
        if only and name not in only:
            continue
        all_ok = True
        new_plate_count = 0
        for edit in EDITS[blueprint]:
            results = apply_edit(blueprint, edit, new_plate_count)
            new_plate_count += 1 if edit[0] == "add" else 0
            for result in results:
                ok = succeeded(result)
                all_ok = all_ok and ok
                lines.append("%s %s %s -> %s%s" % (name, edit[0], edit[1], "" if ok else "FAILED ",
                                                   json.dumps(result)[:300]))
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

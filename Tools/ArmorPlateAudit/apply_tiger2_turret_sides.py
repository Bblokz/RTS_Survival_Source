"""2026-12-06 armour QA: the Tiger II family turret side plates were typed the wrong way round.

On Tiger II, Tiger II 105, E-50, E-75 and the Tiger II Rocketeer, the Turret_SideLeft box sits on the right of the turret
(+Y) and the Turret_SideRight box on the left (-Y), so shells from the left read the right plate and the other way round.
Both plates are 80, so this swaps the two types only; no armour value changes. Proven with tiger2_swap_whatif.txt and
tiger2_rocketeer_whatif.txt (run_armor_audit.sh -ArmorPlateAuditWhatIf=...).

Run headless (no GPU, UECP script bridge must load), with the uassets backed up first:
  UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script="<this> <result.txt>" -nullrhi
Each Blueprint is compiled after its edits and saved only when both edits succeeded and the compile reports no errors.
"""
import json
import sys

import unreal

ROOT = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/"
GRAPH = "SetupArmor"

# Blueprint -> (node typed Turret_SideLeft, node typed Turret_SideRight) in SetupArmor.
SIDE_NODES = {
    ROOT + "TigerII/Ger_Vehicle_TigerII": ("AAD01FEF40C9C5E453EEA983516CF1DD", "943113BF4AF244399EF30DAC0C73ACBA"),
    ROOT + "TigerII/Ger_Vehicle_TigerII_105": ("E960046A48A13E066EBB5D8563721B7F", "B1A7A54A4FBC261CA5F41DA965FB5F8B"),
    ROOT + "E50/Ger_Vehicle_E50": ("BBC717C148FA9092BDF23A815C80F232", "CA959BE1481FDF09624C26AA77E23407"),
    ROOT + "E75/Ger_Vehicle_E75": ("F7800A55454E79C694AE11AA679B9162", "66CE9A7E4FA59639289871B1AC2A93AB"),
    ROOT + "TigerII/Ger_Vehicle_TigerII_Rocketeer": ("ra_t2_s", "ra_t3_s"),
}


def uecp(action, category="blueprint", **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    try:
        return json.loads(raw, strict=False)
    except ValueError:
        return {"raw": raw}


def succeeded(result):
    return isinstance(result, dict) and result.get("ok", True) is not False and "error" not in result


def get_armor_type(blueprint, node_id):
    graph = uecp("get_blueprint_graph", blueprint_path=blueprint, graph_name=GRAPH, detail="full")
    for node in graph.get("nodes", []):
        if node.get("id") == node_id:
            for pin in node.get("pins", []):
                if pin.get("name") == "ArmorType":
                    return pin.get("default")
    return None


def main(argv):
    lines = []
    for blueprint, (left_node, right_node) in SIDE_NODES.items():
        name = blueprint.split("/")[-1]
        before = (get_armor_type(blueprint, left_node), get_armor_type(blueprint, right_node))
        if before != ("Turret_SideLeft", "Turret_SideRight"):
            lines.append("%s NOT CHANGED: expected SideLeft/SideRight, found %s" % (name, before))
            continue
        all_ok = True
        for node_id, new_type in ((left_node, "Turret_SideRight"), (right_node, "Turret_SideLeft")):
            result = uecp("set_pin_default", blueprint_path=blueprint, graph_name=GRAPH, node_id=node_id,
                          pin_name="ArmorType", value=new_type)
            ok = succeeded(result)
            all_ok = all_ok and ok
            lines.append("%s %s -> %s %s%s" % (name, node_id, new_type, "" if ok else "FAILED ", json.dumps(result)[:300]))
        after = (get_armor_type(blueprint, left_node), get_armor_type(blueprint, right_node))
        all_ok = all_ok and after == ("Turret_SideRight", "Turret_SideLeft")
        lines.append("%s after=%s" % (name, after))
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

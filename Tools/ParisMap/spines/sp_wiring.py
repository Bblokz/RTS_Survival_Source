"""Pin check for ALL materials that use a function of the Purple Death: every input of every such function must be connected or have a default.
When a function is built again its pins may get new ids: every material that calls it loses those wires at the next load, without an error in a run without the
graphics card, and is default grey in the game. Changes nothing. Run it in a process of its own after every save of one of the functions, then sp_compile.sh:
    bash sp_run.sh sp_wiring.py compile_users
Writes Saved/Paris/death2/models/function_users.json (function -> materials) and function_users.txt (materials and their instances, read by sp_compile.sh)."""
import json

import unreal

FUNCTIONS = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Materials/Functions"
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/death2/models/function_users"
mel, eal = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
registry = unreal.AssetRegistryHelpers.get_asset_registry()
registry.scan_paths_synchronous(["/Game/RTS_Survival"], False)
registry.wait_for_completion()
prop = unreal.MaterialProperty
PROPERTIES = [getattr(prop, n) for n in dir(prop) if n.startswith("MP_") and n not in ("MP_MAX",)]


def users_of(package):
    return [str(p) for p in registry.get_referencers(package, unreal.AssetRegistryDependencyOptions(include_soft_package_references=False)) or []]


def check(material):
    """Open pins of function calls that a material property reaches. Also names that appear twice: a function whose old nodes were not all deleted."""
    seen, todo, notes, calls = set(), [], [], 0
    for p in PROPERTIES:
        node = mel.get_material_property_input_node(material, p)
        if node:
            todo.append(node)
    if not todo:
        return ["no property is connected"], 0
    while todo:
        node = todo.pop()
        if node.get_path_name() in seen:
            continue
        seen.add(node.get_path_name())
        inputs = list(mel.get_inputs_for_material_expression(material, node))
        if isinstance(node, unreal.MaterialExpressionMaterialFunctionCall):
            function = node.get_editor_property("material_function")
            if not function:
                notes.append("a call without a function")
                continue
            names = [str(n) for n in mel.get_material_expression_input_names(node)]
            if function.get_path_name().startswith(FUNCTIONS):
                calls += 1
                notes += ["%s: pin %s is open" % (function.get_name(), names[n] if n < len(names) else n) for n, source in enumerate(inputs) if not source]
                notes += ["%s: pin %s is there twice" % (function.get_name(), n) for n in sorted(set(names)) if names.count(n) > 1]
        todo += [s for s in inputs if s]
    return notes, calls


functions = [a.split(".")[0] for a in eal.list_assets(FUNCTIONS, False)]
table, materials = {}, {}
for function in functions:
    found, todo = [], [function]
    while todo:                                                                   # a function inside a function counts too
        for user in users_of(todo.pop()):
            asset = unreal.load_asset(user)
            if isinstance(asset, unreal.Material) and user not in found:
                found.append(user)
                materials[user] = asset
            elif isinstance(asset, unreal.MaterialFunction) and user not in functions:
                todo.append(user)
    table[function.split("/")[-1]] = sorted(found)
    print("SP users %s: %s" % (function.split("/")[-1], ", ".join(sorted(f.replace("/Game/RTS_Survival/", "") for f in found)) or "nobody"))
bad, family = 0, set()
for path, material in sorted(materials.items()):
    notes, calls = check(material)
    bad += bool(notes)
    print("SP wiring %-28s %d calls reached %s" % (path.split("/")[-1], calls, "ok" if not notes else "OPEN " + "; ".join(notes)))
    todo = [path]
    while todo:
        p = todo.pop()
        family.add(p)
        todo += [u for u in users_of(p) if u not in family and registry.get_assets_by_package_name(u) and str(registry.get_assets_by_package_name(u)[0].asset_class_path.asset_name) == "MaterialInstanceConstant"]
json.dump(table, open(OUT + ".json", "w"), indent=1)
open(OUT + ".txt", "w").write("\n".join(sorted(family)))
print("SP wiring: %d materials, %d with their instances" % (len(materials), len(family)))
print("SP_DONE bad=%d" % bad)

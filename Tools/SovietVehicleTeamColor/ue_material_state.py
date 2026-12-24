"""State of the vehicle parent materials (--mats=<json list of paths>) and of every instance below them, from a fresh load:
parameters, usage flags, and what feeds Base Color. Run before and after ue_chevron.py --do=materials; compare_state.py compares."""
import json, sys, traceback, unreal
A = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a)
MEL = unreal.MaterialEditingLibrary; R = {"log": [], "errors": [], "saved": {}}; FN = "MF_TeamColor_GuardsChevron"
name = lambda x: x.get_path_name() if x else None
def num(v): return [round(getattr(v, c), 5) for c in "rgba"] if isinstance(v, unreal.LinearColor) else (round(v, 5) if isinstance(v, float) else v)
def params(m, inst):
    d = {}
    for kind, names, get in (("scalar", MEL.get_scalar_parameter_names, MEL.get_material_instance_scalar_parameter_value if inst else MEL.get_material_default_scalar_parameter_value),
                             ("vector", MEL.get_vector_parameter_names, MEL.get_material_instance_vector_parameter_value if inst else MEL.get_material_default_vector_parameter_value),
                             ("texture", MEL.get_texture_parameter_names, MEL.get_material_instance_texture_parameter_value if inst else MEL.get_material_default_texture_parameter_value),
                             ("switch", MEL.get_static_switch_parameter_names, MEL.get_material_instance_static_switch_parameter_value if inst else MEL.get_material_default_static_switch_parameter_value)):
        for n in names(m):
            v = get(m, n); d["%s %s" % (kind, n)] = name(v) if kind == "texture" else num(v)
    return d
def feeds(m, e): return [x for x in MEL.get_inputs_for_material_expression(m, e) if x]
def main():
    reg = unreal.AssetRegistryHelpers.get_asset_registry(); reg.search_all_assets(True)
    base, inst = {}, {}
    for p in json.load(open(A["mats"])):
        m = unreal.load_asset(p); d = {"params": params(m, False)}
        for k in ("blend_mode", "shading_model", "two_sided", "used_with_skeletal_mesh", "used_with_nanite", "used_with_instanced_static_meshes", "used_with_mesh_particles",
                  "used_with_morph_targets", "used_with_static_lighting", "used_with_niagara_mesh_particles", "opacity_mask_clip_value"):
            try: d[k] = str(m.get_editor_property(k))
            except Exception: pass
        ex = [e for e in unreal.ObjectIterator(unreal.MaterialExpression) if e.get_outer() == m]; d["nodes"] = len(ex)
        calls = [e for e in ex if isinstance(e, unreal.MaterialExpressionMaterialFunctionCall) and e.get_editor_property("material_function") and e.get_editor_property("material_function").get_name() == FN]
        d["chevrons"] = len(calls); d["reaches"] = None
        src = MEL.get_material_property_input_node(m, unreal.MaterialProperty.MP_BASE_COLOR); d["base_color"] = src.get_class().get_name() if src else None
        if calls:   # follow Base Color upstream; a named reroute hides its declaration from Python, so its node counts when it is the only one
            todo, seen = [src], []
            while todo:
                e = todo.pop()
                if e in seen: continue
                seen.append(e); todo += feeds(m, e)
                if "NamedRerouteUsage" in e.get_class().get_name(): todo += [x for x in ex if "NamedRerouteDeclaration" in x.get_class().get_name()]
            d["reaches"] = calls[0] in seen; d["texture_in"] = [x.get_class().get_name() for x in feeds(m, calls[0])]
        base[p] = d; stack = [p.split(".")[0]]; done = set()
        while stack:
            for r in reg.get_referencers(stack.pop(), unreal.AssetRegistryDependencyOptions(include_hard_package_references=True, include_soft_package_references=False)) or []:
                r = str(r)
                if r in done or not r.startswith("/Game"): continue
                done.add(r); cls = [str(x.asset_class_path.asset_name) for x in reg.get_assets_by_package_name(r)]
                if "MaterialInstanceConstant" not in cls: continue
                i = unreal.load_asset(r)
                if isinstance(i, unreal.MaterialInstanceConstant): inst[r] = {"parent": name(i.get_editor_property("parent")), "params": params(i, True)}; stack.append(r)
    json.dump({"base": base, "inst": inst}, open(A["out"], "w"), indent=0, sort_keys=True); R["log"].append("%d materials, %d instances" % (len(base), len(inst)))
try: main()
except Exception: R["errors"].append(traceback.format_exc())
json.dump(R, open(A["report"], "w"))

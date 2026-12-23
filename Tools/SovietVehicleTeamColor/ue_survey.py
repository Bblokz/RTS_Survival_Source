"""Read only. --mats=<json list of material paths> --meshes=<json list of mesh paths> --out=<folder>:
survey.json (parent chain, base material, blend mode, what feeds Base Color) and one text file per mesh with
"slot x1 y1 z1 x2 y2 z2 x3 y3 z3" per triangle (mesh cm). Run through run_ue.py."""
import json, os, sys, traceback
import unreal
A = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a)
MEL = unreal.MaterialEditingLibrary
geo, q, ml = unreal.GeometryScript_AssetUtils, unreal.GeometryScript_MeshQueries, unreal.GeometryScript_Materials
R = {"log": [], "errors": [], "saved": {}}
S = {"materials": {}, "bases": {}, "meshes": {}}


def node(e, out, depth=0):
    d = {"cls": e.get_class().get_name().replace("MaterialExpression", ""), "out": out}
    for p in ("parameter_name", "material_function", "description", "desc", "primitive_data_index", "use_custom_primitive_data"):
        try:
            v = e.get_editor_property(p); d[p] = v.get_name() if hasattr(v, "get_name") else str(v)
        except Exception:
            pass
    if depth < 5:
        names = [str(n) for n in MEL.get_material_expression_input_names(e)]
        d["in"] = {}
        for i, s in enumerate(MEL.get_inputs_for_material_expression(CUR, e)):
            if s:
                d["in"][names[i] if i < len(names) else str(i)] = node(s, "", depth + 1)
    return d


for path in json.load(open(A["mats"])):
    try:
        m = unreal.load_asset(path); chain = []
        cur = m
        while isinstance(cur, unreal.MaterialInstance):
            chain.append(cur.get_path_name()); cur = cur.get_editor_property("parent")
        base = cur.get_path_name()
        S["materials"][path] = {"chain": chain, "base": base}
        if base in S["bases"]:
            continue
        CUR = cur; P = unreal.MaterialProperty.MP_BASE_COLOR
        e = MEL.get_material_property_input_node(cur, P)
        S["bases"][base] = {"blend": str(cur.get_editor_property("blend_mode")), "skeletal": cur.get_editor_property("used_with_skeletal_mesh"),
                            "nanite": cur.get_editor_property("used_with_nanite"),
                            "attributes": cur.get_editor_property("use_material_attributes"),
                            "basecolor": node(e, MEL.get_material_property_input_node_output_name(cur, P)) if e else None}
    except Exception:
        R["errors"].append(path + " " + traceback.format_exc())
os.makedirs(A["out"], exist_ok=True)
for path in json.load(open(A["meshes"])):
    try:
        a = unreal.load_asset(path); d = unreal.DynamicMesh(); sk = isinstance(a, unreal.SkeletalMesh)
        (geo.copy_mesh_from_skeletal_mesh if sk else geo.copy_mesh_from_static_mesh)(a, d, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
        slots = [(m.material_interface.get_path_name() if m.material_interface else None) for m in (a.materials if sk else a.static_materials)]
        nanite = None
        if not sk:
            nanite = a.get_editor_property("nanite_settings").get_editor_property("enabled")
        S["meshes"][path] = {"skeletal": sk, "slots": slots, "nanite": nanite}
        rows = []
        for t in range(d.get_triangle_count() * 2):
            if not q.is_valid_triangle_id(d, t):
                continue
            f = ml.get_triangle_material_id(d, t); f = [e for e in f if not isinstance(e, bool)][0] if isinstance(f, tuple) else f
            p = [e for e in q.get_triangle_positions(d, t) if not isinstance(e, bool)]
            rows.append("%d " % f + " ".join("%.2f %.2f %.2f" % (v.x, v.y, v.z) for v in p[:3]))
        open(A["out"] + "/" + path.split(".")[-1] + ".txt", "w").write("\n".join(rows))
    except Exception:
        R["errors"].append(path + " " + traceback.format_exc())
json.dump(S, open(A["out"] + "/survey.json", "w"), indent=1)
R["log"].append("%d materials, %d bases, %d meshes" % (len(S["materials"]), len(S["bases"]), len(S["meshes"])))
json.dump(R, open(A["report"], "w"), indent=1)

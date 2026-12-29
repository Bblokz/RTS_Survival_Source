"""Looks at the saved glass materials in a process of its own: they load, every parameter of the contract is there, nothing is unconnected. Changes nothing."""
import unreal as E
HOME = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Tests/Glass/"
MEL, MP = E.MaterialEditingLibrary, E.MaterialProperty
WANT = {"M_PDG_SpecimenGlass": ("MI_PDG_CrawlerHead", "ThreadTurns ThreadThickness ThreadGlow Smoke Rough", "HeadCentre HeadRadii ThreadColor GlassTint", ""),
        "M_PDG_VolcanicGlass": ("MI_PDG_RamPlate", "Shimmer ShimmerScale Chips Rough", "BaseColor", ""),
        "M_PDG_BombGlass": ("MI_PDG_Growth", "Burn BurnRadius BurnEdge", "BurnOrigin BottleGreen CharColor", "NormalMap MaskMap")}
bad = 0
for name, (instance, numbers, vectors, textures) in WANT.items():
    m, i, notes, calls = E.load_asset(HOME + name), E.load_asset(HOME + instance), [], 0
    if not m or not i:
        print("PDG_FAIL %s or %s does not load" % (name, instance)); bad += 1; continue
    if i.get_editor_property("parent") != m: notes.append("wrong parent")
    for asset, get in ((m, "get_material_default_%s_parameter_value"), (i, "get_material_instance_%s_parameter_value")): pass
    for kind, names in (("scalar", numbers), ("vector", vectors), ("texture", textures)):
        have = [str(n) for n in getattr(MEL, "get_%s_parameter_names" % kind)(m)]
        notes += ["no parameter " + n for n in names.split() if n not in have]
        if len(have) != len(set(have)): notes.append("a %s parameter is there twice" % kind)
        for n in names.split():
            v = getattr(MEL, "get_material_instance_%s_parameter_value" % kind)(i, n)
            print("PDG value %s.%s = %s" % (instance, n, v.get_name() if kind == "texture" and v else ("%.4f %.4f %.4f" % (v.r, v.g, v.b) if kind == "vector" else v)))
    for key, value in dict(blend_mode=E.BlendMode.BLEND_OPAQUE, shading_model=E.MaterialShadingModel.MSM_DEFAULT_LIT, used_with_instanced_static_meshes=True).items():
        if m.get_editor_property(key) != value: notes.append("%s = %s" % (key, m.get_editor_property(key)))
    seen, todo = set(), []
    for p in [getattr(MP, n) for n in dir(MP) if n.startswith("MP_") and n != "MP_MAX"]:
        n = MEL.get_material_property_input_node(m, p)
        if n: todo.append(n)
    ends = len(todo)
    while todo:
        n = todo.pop()
        if n.get_path_name() in seen: continue
        seen.add(n.get_path_name())
        wires = list(MEL.get_inputs_for_material_expression(m, n))
        if isinstance(n, (E.MaterialExpressionCustom, E.MaterialExpressionMaterialFunctionCall, E.MaterialExpressionTransform, E.MaterialExpressionTransformPosition, E.MaterialExpressionVertexInterpolator)):
            calls += 1
            pins = [str(x) for x in MEL.get_material_expression_input_names(n)]
            # A transform keeps optional pins that choose the space; only its first pin counts.
            must = range(1) if isinstance(n, (E.MaterialExpressionTransform, E.MaterialExpressionTransformPosition)) else range(len(pins))
            notes += ["%s: pin %s is open" % (n.get_name(), pins[x]) for x in must if x >= len(wires) or not wires[x]]
        todo += [w for w in wires if w]
    total = MEL.get_num_material_expressions(m)
    if len(seen) != total: notes.append("%d of %d nodes are reached" % (len(seen), total))
    if ends < 5: notes.append("only %d properties connected" % ends)
    bad += bool(notes)
    print("PDG verify %-22s %d properties, %d nodes, %d with inputs checked: %s" % (name, ends, total, calls, "ok" if not notes else "BAD " + "; ".join(notes)))
print("PDG_DONE step=verify errors=%d" % bad)

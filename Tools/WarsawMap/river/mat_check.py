"""Read-only: walks the graph of M_WAR_RIV_Sludge from its outputs and names every input that is empty; lists what BP_WAR_Sludge shows.   sh ue.sh mat_check.py matcheck"""
import unreal
H = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/River/"
MEL, P = unreal.MaterialEditingLibrary, unreal.MaterialProperty
m, bad, seen = unreal.load_asset(H + "Materials/M_WAR_RIV_Sludge"), [], set()
def walk(e):
    if e is None or e.get_name() in seen:
        return
    seen.add(e.get_name())
    names, ins = list(MEL.get_material_expression_input_names(e)), list(MEL.get_inputs_for_material_expression(m, e))
    unreal.log_warning("RIVER %s %s" % (e.get_name(), [(str(n), i.get_name() if i else None) for n, i in zip(names, ins)]))
    for n, i in zip(names, ins):
        if i is None and not isinstance(e, (unreal.MaterialExpressionTextureSampleParameter2D, unreal.MaterialExpressionPanner, unreal.MaterialExpressionClamp)):
            bad.append((e.get_name(), str(n)))
        if i is None and str(n) in ("UVs", "Coordinate", "Input", "Coordinates", "None", ""):
            bad.append((e.get_name(), str(n)))
        walk(i)
for p in (P.MP_BASE_COLOR, P.MP_NORMAL, P.MP_ROUGHNESS, P.MP_SPECULAR):
    e = MEL.get_material_property_input_node(m, p)
    if e is None:
        bad.append(("output", str(p)))
    walk(e)
mi = unreal.load_asset(H + "Materials/MI_WAR_RIV_SludgeFlow")
unreal.log_warning("RIVER MI " + str([(k, round(MEL.get_material_instance_scalar_parameter_value(mi, k), 2)) for k in ("CrustRoughness", "CrustWidth", "CrustEdge", "CrustFlat", "OilRoughness", "FilmRoughness", "Specular")]))
unreal.log_warning("RIVER tint %s" % MEL.get_material_instance_vector_parameter_value(mi, "SludgeTint"))
unreal.log_warning("RIVER reached %d of %d expressions" % (len(seen), MEL.get_num_material_expressions(m)))
if len(seen) != MEL.get_num_material_expressions(m):
    bad.append("loose nodes")
unreal.log_warning("RIVER problems %s" % (bad or "none"))
unreal.log_warning("RIVER done")

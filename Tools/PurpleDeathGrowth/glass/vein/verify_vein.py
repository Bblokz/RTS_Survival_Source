"""Looks at the saved vein material in a process of its own. Changes nothing."""
import sys
import unreal as E
sys.dont_write_bytecode = True
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/glass/vein")
import vein_shader as S
HOME = "/Game/RTS_Survival/Units/PurpleDeath/Shared/"
MEL, MP = E.MaterialEditingLibrary, E.MaterialProperty
m, i, bad = E.load_asset(HOME + "M_PD_GlassVein"), E.load_asset(HOME + "MI_PD_GlassVein"), []
if not m or not i: bad.append("does not load")
else:
    if i.get_editor_property("parent") != m: bad.append("wrong parent")
    for name, k, v in S.VEIN_IN[2:]:
        got = getattr(MEL, "get_material_instance_%s_parameter_value" % ("vector" if k == 3 else "scalar"))(i, name)
        have = [str(n) for n in getattr(MEL, "get_%s_parameter_names" % ("vector" if k == 3 else "scalar"))(m)]
        if have.count(name) != 1: bad.append("parameter %s is there %d times" % (name, have.count(name)))
        if max(abs(a - b) for a, b in zip((got.r, got.g, got.b) if k == 3 else (got,), v if k == 3 else (v,))) > 1e-4: bad.append("%s = %s" % (name, got))
    for key, v in dict(blend_mode=E.BlendMode.BLEND_OPAQUE, shading_model=E.MaterialShadingModel.MSM_DEFAULT_LIT, used_with_skeletal_mesh=True, tangent_space_normal=True).items():
        if m.get_editor_property(key) != v: bad.append("%s = %s" % (key, m.get_editor_property(key)))
    ends = {p: MEL.get_material_property_input_node(m, getattr(MP, "MP_" + p)) for p in ("BASE_COLOR", "NORMAL", "ROUGHNESS", "SPECULAR", "METALLIC", "EMISSIVE_COLOR")}
    bad += ["%s is open" % p for p, n in ends.items() if not n]
    c = ends["BASE_COLOR"]; wires = list(MEL.get_inputs_for_material_expression(m, c)); pins = MEL.get_material_expression_input_names(c)
    bad += ["pin %s is open" % p for p, w in zip(pins, wires) if not w]
    if len(pins) != len(S.VEIN_IN) or len(wires) != len(pins): bad.append("%d pins, %d wires" % (len(pins), len(wires)))
    if MEL.get_num_material_expressions(m) != len(S.VEIN_IN) + 1: bad.append("%d nodes" % MEL.get_num_material_expressions(m))
E.log("PDV verify: %s" % ("; ".join(bad) or "ok"))
E.log("PDV_DONE step=verify errors=%d" % len(bad))

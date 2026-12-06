import unreal, json
out=[]
M = unreal.load_asset("/Game/RTS_Survival/Blueprints/GameUI/MiniMap/M_UI_MiniMap")
MEL = unreal.MaterialEditingLibrary
out.append("domain %s blend %s" % (M.get_editor_property("material_domain"), M.get_editor_property("blend_mode")))
for prop in [unreal.MaterialProperty.MP_EMISSIVE_COLOR, unreal.MaterialProperty.MP_OPACITY, unreal.MaterialProperty.MP_OPACITY_MASK, unreal.MaterialProperty.MP_BASE_COLOR]:
    n = MEL.get_material_property_input_node(M, prop)
    out.append("%s -> %s %s" % (prop, n.get_class().get_name() if n else None, n.get_name() if n else ""))
    if n and n.get_class().get_name()=="MaterialExpressionCustom":
        out.append("CODE: " + n.get_editor_property("code"))
        out.append("INPUTS: " + str([i.get_editor_property("input_name") for i in n.get_editor_property("inputs")]))
        out.append("OUT: %s" % n.get_editor_property("output_type"))
out.append("num expr %d" % MEL.get_num_material_expressions(M))
for p in MEL.get_scalar_parameter_names(M): out.append("S %s" % p)
for p in MEL.get_vector_parameter_names(M): out.append("V %s" % p)
for p in MEL.get_texture_parameter_names(M): out.append("T %s" % p)
open(r"D:/UE5Projects/RTS_Survival/Source/Tools/RoundMiniMap/probe_mat.txt","w",encoding="utf-8").write("\n".join(out))

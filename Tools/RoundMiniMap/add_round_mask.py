"""Adds a frame-space round mask to M_UI_MiniMap: Opacity *= RoundMask(UV).
RoundMaskCenter (vector, xy = image UV at the frame centre), RoundMaskRadius (image UV; default 10 = off),
RoundMaskFeather (image UV). Driven by UW_MiniMap in round mode."""
import unreal
out = []
PATH = "/Game/RTS_Survival/Blueprints/GameUI/MiniMap/M_UI_MiniMap"
M = unreal.load_asset(PATH)
MEL = unreal.MaterialEditingLibrary
names = [str(p) for p in MEL.get_scalar_parameter_names(M)]
if "RoundMaskRadius" in names:
    out.append("already has RoundMaskRadius; nothing to do")
else:
    opacity_src = MEL.get_material_property_input_node(M, unreal.MaterialProperty.MP_OPACITY)
    out.append("opacity src %s" % opacity_src.get_name())
    X0, Y0 = -600, 900
    uv = MEL.create_material_expression(M, unreal.MaterialExpressionTextureCoordinate, X0 - 400, Y0)
    centre = MEL.create_material_expression(M, unreal.MaterialExpressionVectorParameter, X0 - 400, Y0 + 120)
    centre.set_editor_property("parameter_name", "RoundMaskCenter")
    centre.set_editor_property("default_value", unreal.LinearColor(0.5, 0.5, 0.0, 0.0))
    radius = MEL.create_material_expression(M, unreal.MaterialExpressionScalarParameter, X0 - 400, Y0 + 320)
    radius.set_editor_property("parameter_name", "RoundMaskRadius")
    radius.set_editor_property("default_value", 10.0)
    feather = MEL.create_material_expression(M, unreal.MaterialExpressionScalarParameter, X0 - 400, Y0 + 420)
    feather.set_editor_property("parameter_name", "RoundMaskFeather")
    feather.set_editor_property("default_value", 0.004)
    custom = MEL.create_material_expression(M, unreal.MaterialExpressionCustom, X0, Y0)
    custom.set_editor_property("description", "RoundMask")
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    custom.set_editor_property("code",
        "float D = distance(UV, Centre.xy);\n"
        "return saturate((Radius - D) / max(Feather, 1e-5));")
    inputs = []
    for n in ["UV", "Centre", "Radius", "Feather"]:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        inputs.append(ci)
    custom.set_editor_property("inputs", inputs)
    ok = []
    ok.append(MEL.connect_material_expressions(uv, "", custom, "UV"))
    ok.append(MEL.connect_material_expressions(centre, "", custom, "Centre"))
    ok.append(MEL.connect_material_expressions(radius, "", custom, "Radius"))
    ok.append(MEL.connect_material_expressions(feather, "", custom, "Feather"))
    mul = MEL.create_material_expression(M, unreal.MaterialExpressionMultiply, X0 + 300, Y0)
    ok.append(MEL.connect_material_expressions(opacity_src, "", mul, "A"))
    ok.append(MEL.connect_material_expressions(custom, "", mul, "B"))
    ok.append(MEL.connect_material_property(mul, "", unreal.MaterialProperty.MP_OPACITY))
    out.append("connections %s" % ok)
    MEL.recompile_material(M)
    after = MEL.get_material_property_input_node(M, unreal.MaterialProperty.MP_OPACITY)
    out.append("opacity now from %s" % after.get_name())
    if all(ok):
        out.append("saved %s" % unreal.EditorAssetLibrary.save_asset(PATH, only_if_is_dirty=False))
    else:
        out.append("NOT SAVED")
open(r"D:/UE5Projects/RTS_Survival/Source/Tools/RoundMiniMap/add_round_mask_out.txt", "w").write("\n".join(out))

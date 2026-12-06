"""Creates the zoom dial materials of the round minimap (concept A's lobed knob), both UI translucent:
  M_UI_MiniMapZoomDial      - six-lobed gunmetal knob with a cream pointer. DialAngle (screen degrees, clockwise
                              from +X) turns the lobes and the pointer; the light stays fixed top-left.
  M_UI_MiniMapZoomDialScale - tick arc around the knob. DialStartAngle/DialEndAngle/ZoomSteps match the C++ round
                              settings; ZoomShare (0..1) lights the ticks up to the current zoom.
UW_MiniMap drives the parameters. Rerun with MINIMAP_DIAL_REPLACE=1 to rebuild existing assets."""
import os
import unreal

FOLDER = "/Game/RTS_Survival/Blueprints/GameUI/MiniMap"
MEL = unreal.MaterialEditingLibrary
OUT_FILE = r"D:/UE5Projects/RTS_Survival/Source/Tools/RoundMiniMap/make_zoom_dial_materials_out.txt"
out = []

KNOB_CODE = """
float2 P = UV * 2.0 - 1.0;
float R = length(P);
float A = atan2(P.y, P.x);
float Ang = radians(DialAngle);
// Six rounded lobes; they turn with the dial.
float Lobes = cos(6.0 * (A - Ang));
float BodyR = 0.80 + 0.085 * Lobes;
float Edge = BodyR - R;
float BodyA = smoothstep(0.0, 0.035, Edge);
// Soft drop shadow down-right.
float2 SP = P - float2(0.07, 0.09);
float ShadowR = length(SP);
float SA = (1.0 - smoothstep(0.70, 0.98, ShadowR)) * ShadowOpacity;
// Bevel: the outer band tilts outward; the cap is flat with a groove at its rim.
float2 Dir = R > 0.0001 ? P / R : float2(0.0, 0.0);
float Bevel = 1.0 - smoothstep(0.0, 0.16, Edge);
float CapGroove = 1.0 - smoothstep(0.0, 0.035, abs(R - CapRadius));
float3 N = normalize(float3(Dir * (Bevel * 0.95 + CapGroove * -0.6), 1.0));
float3 L = normalize(float3(-0.55, -0.65, 0.55));
float NdL = saturate(dot(N, L));
float3 H = normalize(L + float3(0.0, 0.0, 1.0));
float Sp = pow(saturate(dot(N, H)), 30.0) * Spec;
// Turned (concentric) machining on the cap; brushed flutes on the lobes.
float Rings = R < CapRadius ? (0.93 + 0.07 * sin(R * 140.0)) : (0.90 + 0.10 * sin(A * 48.0));
float3 Body = Base * (0.30 + 1.30 * NdL) * Rings * (1.0 - 0.45 * CapGroove) + Sp;
// Cream pointer from the cap centre out over the lobe, tapering towards the tip.
float2 Q = float2(cos(Ang) * P.x + sin(Ang) * P.y, -sin(Ang) * P.x + cos(Ang) * P.y);
float HalfWidth = lerp(0.075, 0.045, saturate((Q.x - 0.15) / 0.75));
float Pointer = smoothstep(HalfWidth, HalfWidth - 0.025, abs(Q.y))
              * smoothstep(0.12, 0.17, Q.x) * smoothstep(0.90, 0.86, Q.x);
Body = lerp(Body, PointerColor * (0.75 + 0.35 * NdL), Pointer);
float OutA = BodyA + SA * (1.0 - BodyA);
float3 OutC = OutA > 0.0001 ? Body * BodyA / OutA : float3(0.0, 0.0, 0.0);
return float4(OutC, OutA);
"""

SCALE_CODE = """
float2 P = UV * 2.0 - 1.0;
float R = length(P);
float A = degrees(atan2(P.y, P.x));
float Span = DialEndAngle - DialStartAngle;
float Intervals = max(1.0, round(ZoomSteps * MinorPerStep));
float T = (A - DialStartAngle) / Span;
float Index = clamp(round(T * Intervals), 0.0, Intervals);
float TickAngle = DialStartAngle + Index / Intervals * Span;
// Distance across the tick, in the same units as R.
float Across = abs(radians(A - TickAngle)) * R;
float bMajor = abs(fmod(Index, MinorPerStep)) < 0.5 ? 1.0 : 0.0;
float Outer = lerp(MinorOuter, MajorOuter, bMajor);
float Width = lerp(TickHalfWidth * 0.7, TickHalfWidth, bMajor);
float Tick = smoothstep(Width + 0.02, Width, Across)
           * smoothstep(InnerRadius - 0.02, InnerRadius, R) * smoothstep(Outer + 0.02, Outer, R);
// Ticks up to the current zoom are lit; the rest stay dim.
float bLit = Index / Intervals <= ZoomShare + 0.001 ? 1.0 : 0.0;
float Alpha = Tick * lerp(DimOpacity, 1.0, bLit);
return float4(TickColor, Alpha);
"""


def make_material(name, description, code, scalars, vectors):
    path = FOLDER + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        if os.environ.get("MINIMAP_DIAL_REPLACE") != "1":
            out.append("%s exists (set MINIMAP_DIAL_REPLACE=1 to rebuild)" % name)
            return
        unreal.EditorAssetLibrary.delete_asset(path)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    material = tools.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    custom = MEL.create_material_expression(material, unreal.MaterialExpressionCustom, -400, 0)
    custom.set_editor_property("description", description)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    custom.set_editor_property("code", code)
    inputs = []
    input_names = ["UV"] + [s[0] for s in scalars] + [v[0] for v in vectors]
    for input_name in input_names:
        custom_input = unreal.CustomInput()
        custom_input.set_editor_property("input_name", input_name)
        inputs.append(custom_input)
    custom.set_editor_property("inputs", inputs)
    ok = []
    uv = MEL.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -900, 0)
    ok.append(MEL.connect_material_expressions(uv, "", custom, "UV"))
    y = 100
    for param_name, value in scalars:
        expression = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -900, y)
        expression.set_editor_property("parameter_name", param_name)
        expression.set_editor_property("default_value", value)
        ok.append(MEL.connect_material_expressions(expression, "", custom, param_name))
        y += 100
    for param_name, colour in vectors:
        expression = MEL.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -900, y)
        expression.set_editor_property("parameter_name", param_name)
        expression.set_editor_property("default_value", colour)
        ok.append(MEL.connect_material_expressions(expression, "", custom, param_name))
        y += 100
    rgb = MEL.create_material_expression(material, unreal.MaterialExpressionComponentMask, -150, 0)
    for channel, value in (("r", True), ("g", True), ("b", True), ("a", False)):
        rgb.set_editor_property(channel, value)
    alpha = MEL.create_material_expression(material, unreal.MaterialExpressionComponentMask, -150, 200)
    for channel, value in (("r", False), ("g", False), ("b", False), ("a", True)):
        alpha.set_editor_property(channel, value)
    ok.append(MEL.connect_material_expressions(custom, "", rgb, ""))
    ok.append(MEL.connect_material_expressions(custom, "", alpha, ""))
    ok.append(MEL.connect_material_property(rgb, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR))
    ok.append(MEL.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY))
    MEL.recompile_material(material)
    # A new Opacity pin can still compile its constant over the wired chain (see MiniMapControls.md).
    cleared = unreal.MiniMapAssetTools.clear_opacity_constant(material)
    out.append("%s connections %s opacity_wired %s" % (name, ok, cleared))
    out.append("%s saved %s" % (name, unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)))


make_material(
    "M_UI_MiniMapZoomDial", "LobedDial", KNOB_CODE,
    [("DialAngle", -25.0), ("CapRadius", 0.42), ("Spec", 0.6), ("ShadowOpacity", 0.55)],
    [("Base", unreal.LinearColor(0.15, 0.155, 0.165, 1.0)),
     ("PointerColor", unreal.LinearColor(0.93, 0.86, 0.70, 1.0))])

make_material(
    "M_UI_MiniMapZoomDialScale", "DialTicks", SCALE_CODE,
    [("DialStartAngle", -25.0), ("DialEndAngle", 115.0), ("ZoomSteps", 3.0), ("MinorPerStep", 2.0),
     ("ZoomShare", 0.0), ("InnerRadius", 0.64), ("MajorOuter", 0.80), ("MinorOuter", 0.72),
     ("TickHalfWidth", 0.04), ("DimOpacity", 0.45)],
    [("TickColor", unreal.LinearColor(0.93, 0.86, 0.70, 1.0))])

open(OUT_FILE, "w").write("\n".join(out))

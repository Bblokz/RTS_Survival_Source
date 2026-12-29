"""Makes or renews M_Velbert_ShellRing, the target ring of the howitzers. Run: bash mission/job.sh py:<this file>

AVelbertShellMark lays a mesh of narrow bands on the ground; UV0 is the place from the middle in radii, so everything is drawn here in cm.
The widths and shares below must fit on those bands (VelbertShellMarksPrivate in VelbertShellMarks.cpp). C++ sets RadiusCm and Clock.
No depth test: the shader compares the depth itself, so rough ground does not bite pieces out of the ring and units still cover it.
"""
import sys
import traceback

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/mission/content")
import ue                       # noqa: E402

FOLDER = ue.DATA + "ShellRing"
NAME = "M_Velbert_ShellRing"
PATH = FOLDER + "/" + NAME
mel = unreal.MaterialEditingLibrary

HLSL = """
float2 q = Place * RadiusCm;
float r = length(q);
float aa = max(length(fwidth(q)) * 0.7, 0.5);
#define LINE_MASK(Off, Half) saturate(((Half) - abs(Off)) / aa + 0.5)

// The clock starts in the north (+X) and runs clockwise.
float turn = frac(atan2(q.y, q.x) / 6.2831853 + 1.0) * Dashes;
float gapCm = 6.2831853 * RadiusCm / Dashes;
float along = (frac(turn) - 0.5) * gapCm;
float lit = saturate(Clock * Dashes - floor(turn));
float halfDash = 0.5 * gapCm * 0.68;

float outer = LINE_MASK(r - (RadiusCm - 25.0), 25.0) * LINE_MASK(along, halfDash);
float outerEdge = LINE_MASK(r - (RadiusCm - 25.0), 36.0) * LINE_MASK(along, halfDash + 11.0);
float inner = LINE_MASK(r - 0.75 * RadiusCm, 8.0);
float innerEdge = LINE_MASK(r - 0.75 * RadiusCm, 16.0);
float2 u = abs(q);
float tickAlong = (u.x + u.y) * 0.70710678 - 0.66 * RadiusCm;
float tickAside = (u.x - u.y) * 0.70710678;
float tick = LINE_MASK(tickAside, 10.0) * LINE_MASK(tickAlong, 0.06 * RadiusCm);
float tickEdge = LINE_MASK(tickAside, 18.0) * LINE_MASK(tickAlong, 0.06 * RadiusCm + 8.0);
float tint = Tint * smoothstep(RadiusCm - 300.0, RadiusCm - 50.0, r) * step(r, RadiusCm);

float thin = max(inner, tick);
float edge = max(outerEdge, max(innerEdge, tickEdge)) * EdgeOpacity;
// Painted one over the other: tint, dark edge, thin lines, dashes.
float3 c = Orange * 0.5 * tint;
float a = tint;
c = c * (1.0 - edge);                      a = edge + a * (1.0 - edge);
float t = thin * ThinOpacity;
c = lerp(c, Orange * ThinLight, t);        a = t + a * (1.0 - t);
float d = outer * lerp(DimOpacity, 1.0, lit);
c = lerp(c, lerp(Orange * DimLight, LitOrange, lit), d);  a = d + a * (1.0 - d);

// Ground that hides less than this is only rough ground. Rock faces are rougher.
float allowed = lerp(35.0, 130.0, Edge);
float seen = saturate((Scene + allowed - Pixel) / 8.0);
return float4(c / max(a, 0.0001), a * seen * Fade);
"""


def main():
    if ue.EAL.does_asset_exist(PATH):
        material = unreal.load_asset(PATH)
        # One call leaves every second node behind, and an old parameter of the same name would keep its old value.
        for _ in range(20):
            if mel.get_num_material_expressions(material) == 0:
                break
            mel.delete_all_material_expressions(material)
        if mel.get_num_material_expressions(material):
            raise RuntimeError("old nodes are left: %d" % mel.get_num_material_expressions(material))
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    if material is None:
        raise RuntimeError("could not make " + PATH)
    for name, value in (("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT), ("shading_model", unreal.MaterialShadingModel.MSM_UNLIT),
                        ("two_sided", True), ("disable_depth_test", True)):
        material.set_editor_property(name, value)

    def node(kind, x, y, **props):
        made = mel.create_material_expression(material, getattr(unreal, "MaterialExpression" + kind), x, y)
        for key, value in props.items():
            made.set_editor_property(key, value)
        return made

    def scalar(name, value, y):
        return node("ScalarParameter", -900, y, parameter_name=name, default_value=value)

    def colour(name, value, y):
        return node("VectorParameter", -900, y, parameter_name=name, default_value=unreal.LinearColor(*value, 1.0))

    # The film curve of the map turns a bright orange to cream (1.15, 0.42, 0.06 became 249, 214, 128 on screen), so LitOrange holds little green.
    vertex = node("VertexColor", -900, 700)
    sources = [
        ("Place", node("TextureCoordinate", -900, -700), ""), ("RadiusCm", scalar("RadiusCm", 2484.0, -600), ""),
        ("Clock", scalar("Clock", 0.0, -500), ""), ("Dashes", scalar("Dashes", 48.0, -400), ""),
        ("Tint", scalar("Tint", 0.08, -300), ""), ("EdgeOpacity", scalar("EdgeOpacity", 0.55, -200), ""),
        ("ThinOpacity", scalar("ThinOpacity", 0.8, -100), ""), ("ThinLight", scalar("ThinLight", 0.45, 0), ""),
        ("DimOpacity", scalar("DimOpacity", 0.75, 100), ""), ("DimLight", scalar("DimLight", 0.18, 200), ""),
        ("Orange", colour("Orange", (1.0, 0.27, 0.03), 300), ""), ("LitOrange", colour("LitOrange", (1.0, 0.10, 0.0), 500), ""),
        ("Edge", vertex, "R"), ("Fade", vertex, "A"),
        ("Scene", node("SceneDepth", -900, 850), ""), ("Pixel", node("PixelDepth", -900, 950), ""),
    ]
    inputs = []
    for name, _, _ in sources:
        row = unreal.CustomInput()
        row.set_editor_property("input_name", name)
        inputs.append(row)
    ring = node("Custom", -400, 0, code=HLSL, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT4, description="Target ring", inputs=inputs)
    for name, source, pin in sources:
        names = [str(n) for n in mel.get_material_expression_input_names(ring)]
        if name not in names:
            raise RuntimeError("the custom node has no input %s: %s" % (name, names))
        if not mel.connect_material_expressions(source, pin, ring, name):
            raise RuntimeError("not connected: %s" % name)
    light = node("ComponentMask", -100, 0, r=True, g=True, b=True, a=False)
    cover = node("ComponentMask", -100, 200, r=False, g=False, b=False, a=True)
    for mask, slot in ((light, unreal.MaterialProperty.MP_EMISSIVE_COLOR), (cover, unreal.MaterialProperty.MP_OPACITY)):
        if not mel.connect_material_expressions(ring, "", mask, "") or not mel.connect_material_property(mask, "", slot):
            raise RuntimeError("not connected: %s" % slot)
    mel.layout_material_expressions(material)
    mel.recompile_material(material)
    ue.OWN.add(PATH)
    ue.save(PATH)
    ue.log("ring material: %d nodes, inputs %d" % (mel.get_num_material_expressions(material), len(sources)))


try:
    main()
except Exception:
    ue.problem(traceback.format_exc())
ue.finish("shell ring")

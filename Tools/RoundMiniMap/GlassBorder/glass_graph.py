"""Round minimap glass: the six shader bodies (border + pane for V1..V3) and the graph builder.

Imported by build_round_glass.py (saves the UI-domain masters + instances) and render_previews.py (builds unsaved
Surface/Unlit twins of the same code for render-target previews), so the shipping material and the preview twin can
never diverge.

Coordinates in every body: d = (UV - 0.5) * 2, so |d| = 1 at the widget edge; radii are shares of the half-size.
Light comes from the top left of the screen and never turns (the glass is fixed, only the map under it turns).
"""
import unreal

FOLDER = "/Game/RTS_Survival/Blueprints/GameUI/MiniMap/RoundGlass"

# --------------------------------------------------------------------------------------------- shared HLSL pieces

PRELUDE = r"""
// ---- geometry shared by the border and the pane (same seam AA, so they never gap or double up)
float2 uvPerPixel = max(fwidth(UV), 0.000001);
float pxPerUnit = 0.5 / max(uvPerPixel.x, uvPerPixel.y);   // pixels per radius unit (1 = widget edge)
float px = 1.0 / pxPerUnit;                                 // one pixel in radius units
float2 d = (UV - 0.5) * 2.0;                                // y down
float r = length(d);
float2 outward = d / max(r, 0.00001);
float rIn = clamp(InnerRadius, 0.05, 0.99);
float rOut = 1.0 - 1.25 * px;                               // inset: the AA edge never touches the quad edge
float paneMask = saturate((rIn - r) * pxPerUnit + 0.5);     // pane + ring coverage add up to 1 at the seam
float ringMask = (1.0 - paneMask) * saturate((rOut - r) * pxPerUnit + 0.5);
float2 keyLight2 = normalize(float2(-0.6, -0.8));            // HUD light, top left, fixed on screen
float lit = saturate(dot(outward, keyLight2) * 0.5 + 0.5);   // 1 on the top-left side of the circle
float ringT = saturate((r - rIn) / max(rOut - rIn, px));     // 0 inner edge .. 1 outer edge
float edgeOutPx = (rOut - r) * pxPerUnit;                   // px to the outer edge
float edgeInPx = (r - rIn) * pxPerUnit;                     // px to the inner edge (negative over the map)
float depthIn = saturate((rIn - r) / rIn);                  // 0 at the rim .. 1 at the centre
float3 glassWhite = float3(0.93, 0.95, 0.97);
"""

FROST = r"""
// ---- frost: two octaves of value noise (M_UI_MiniMapGlass)
float2 frostCell = UV * FrostScale;
float frost = 0.0;
float frostAmp = 0.65;
for (int octave = 0; octave < 2; octave++)
{
    float2 fc = floor(frostCell); float2 ff = frac(frostCell); ff = ff * ff * (3.0 - 2.0 * ff);
    float fa = frac(sin(dot(fc, float2(127.1, 311.7))) * 43758.5453);
    float fb = frac(sin(dot(fc + float2(1, 0), float2(127.1, 311.7))) * 43758.5453);
    float fcc = frac(sin(dot(fc + float2(0, 1), float2(127.1, 311.7))) * 43758.5453);
    float fd = frac(sin(dot(fc + float2(1, 1), float2(127.1, 311.7))) * 43758.5453);
    frost += lerp(lerp(fa, fb, ff.x), lerp(fcc, fd, ff.x), ff.y) * frostAmp;
    frostCell = frostCell * 2.3 + 11.7; frostAmp *= 0.45;
}
frost = saturate(frost * frost * 1.4);
"""

SCRATCH = r"""
// ---- scratches: one hashed tapered segment per cell, 3x3 neighbourhood (M_UI_MiniMapGlass / M_UI_GlassPane)
float scratch = 0.0;
float2 scratchUV = UV * ScratchDensity;
float2 scratchBase = floor(scratchUV);
float pxPerCell = 2.0 * pxPerUnit / max(ScratchDensity, 0.001);
for (int cy = -1; cy <= 1; cy++)
{
    for (int cx = -1; cx <= 1; cx++)
    {
        float2 cell = scratchBase + float2(cx, cy);
        float4 h = frac(sin(float4(dot(cell, float2(12.9898, 78.233)), dot(cell, float2(39.3468, 11.135)),
                                   dot(cell, float2(73.156, 52.235)), dot(cell, float2(94.673, 23.781))) + ScratchSeed) * 43758.5453);
        if (h.x > ScratchCoverage) continue;
        float angle = h.y * 3.14159;
        float2 dir = float2(cos(angle), sin(angle));
        float halfLength = ScratchLength * (0.35 + 0.65 * h.z) * 0.5;
        float2 a = cell + 0.5 + (h.wz - 0.5) * 0.6 - dir * halfLength;
        float2 pa = scratchUV - a;
        float along = saturate(dot(pa, dir) / (2.0 * halfLength));
        float distPx = length(pa - dir * along * 2.0 * halfLength) * pxPerCell;
        scratch = max(scratch, saturate(1.0 - distPx / ScratchWidthPx) * sin(along * 3.14159) * (0.45 + 0.55 * h.w));
    }
}
"""

STREAK = r"""
// ---- diagonal reflection streak in screen space (M_UI_MiniMapGlass)
float streakAngle = radians(StreakAngle);
float2 streakNormal = float2(-sin(streakAngle), cos(streakAngle));
float streakCoord = dot(d * 0.5, streakNormal) - StreakOffset;
float streak = exp(-pow(streakCoord / max(StreakWidth, 0.001), 2.0) * 4.0);
"""

TUBE = r"""
// ---- ring cross-section as a rounded glass tube: -1 inner edge .. +1 outer edge
float s = ringT * 2.0 - 1.0;
float bulge = sqrt(saturate(1.0 - s * s));
float3 n = normalize(float3(outward * s * BevelStrength, bulge + 0.08));
float3 keyLight3 = normalize(float3(-0.5, -0.62, 0.6));
float3 halfVec = normalize(keyLight3 + float3(0.0, 0.0, 1.0));
float diffuse = saturate(dot(n, keyLight3));
float fres = pow(1.0 - saturate(n.z), 2.0);
"""

# --------------------------------------------------------------------------------------------- V1: Klarglas

BORDER_V1 = PRELUDE + FROST + SCRATCH + STREAK + r"""
// ===== V1 border: clear thin lens rim, M_UI_MiniMapGlass rim maths bent into a ring
float fresnel = pow(ringT, FresnelPower);
float rimLine = saturate(1.0 - abs(edgeOutPx - RimWidthPx * 1.5) / RimWidthPx) * (0.35 + 0.65 * lit) * RimIntensity;
// the inner edge of the lens catches the light on the far side (light refracted through the glass)
float innerRim = saturate(1.0 - abs(edgeInPx - RimWidthPx * 1.3) / RimWidthPx) * (0.2 + 0.8 * (1.0 - lit)) * RimIntensity * 0.7;
float outerLip = saturate(1.0 - edgeOutPx / 1.5) * InnerShadow;
float innerLip = saturate(1.0 - abs(edgeInPx - 0.3) / 1.1) * InnerShadow * 0.8;
float sheen = sin(ringT * 3.14159) * pow(lit, 3.0) * SheenIntensity;
float ringStreak = streak * StreakIntensity * (0.4 + 0.6 * sin(ringT * 3.14159));
float ringFrost = frost * FrostIntensity * (0.3 + 0.7 * fresnel);
float ringScratch = scratch * ScratchIntensity;
float tintAlpha = EdgeTint.a * (0.3 + 0.7 * fresnel);
float highlight = rimLine + innerRim + sheen + ringStreak + ringFrost + ringScratch;
float3 ringPm = EdgeTint.rgb * tintAlpha + glassWhite * highlight;
float ringA = saturate(tintAlpha + highlight + outerLip + innerLip);

// ---- light spill: the lit glass throws a little light over the map edge
float spillDepth = (rIn - r) / max(SpillWidth * rIn, px);
float spillFall = pow(saturate(1.0 - spillDepth), 2.0);
float spillDir = lerp(1.0, 0.25 + 0.75 * lit, SpillDirectional);
float spillA = SpillIntensity * spillFall * spillDir;

float3 pm = ringPm * ringMask + SpillColor.rgb * spillA * paneMask;
float alpha = saturate(ringA * ringMask + spillA * paneMask);
return float4(pm / max(alpha, 0.0001), alpha);
"""

PANE_V1 = PRELUDE + FROST + SCRATCH + STREAK + r"""
// ===== V1 pane: clear glass over the map, M_UI_MiniMapGlass reflection / frost / scratches
float edgeness = saturate(1.0 - depthIn / 0.45);            // 1 at the rim, 0 from 45% inward
float shadow = pow(saturate(1.0 - depthIn / max(InnerShadowWidth, 0.001)), 2.0) * InnerShadow * (0.75 + 0.25 * (1.0 - lit));
float paneStreak = streak * StreakIntensity * (0.5 + 0.5 * edgeness);
float crescent = exp(-pow((r / rIn - 0.88) / 0.05, 2.0)) * pow(lit, 4.0) * CrescentIntensity;
float sky = saturate(-d.y / rIn * 0.5 + 0.5) * SkyIntensity;
float paneFrost = frost * FrostIntensity * lerp(1.0, edgeness, FrostEdgeBias);
float paneScratch = scratch * ScratchIntensity * lerp(1.0, edgeness, ScratchEdgeBias);
float highlight = paneStreak + crescent + sky + paneFrost + paneScratch;
float3 pm = GlassTint.rgb * GlassTint.a + glassWhite * highlight;
float alpha = saturate(GlassTint.a + highlight + shadow);
return float4(pm / max(alpha, 0.0001), alpha * paneMask);
"""

# --------------------------------------------------------------------------------------------- V2: Prismenring

BORDER_V2 = PRELUDE + SCRATCH + TUBE + r"""
// ===== V2 border: thick bevelled glass ring, lit like the M_UI_GlassResourceIcon domes under the map
float spec = pow(saturate(dot(n, halfVec)), Gloss) * SpecIntensity * (0.25 + 0.75 * lit * lit);
// rim reflection: a sharp line near the outer edge on the lit side (resource dome rimReflect)
float rimReflect = saturate(1.0 - abs(edgeOutPx - RimWidthPx * 2.0) / RimWidthPx) * pow(lit, 1.5) * RimIntensity;
// bounce: light focused through the ring lands on the far (bottom right) inner slope (resource dome bounce)
float bounce = exp(-pow((s + 0.35) / 0.32, 2.0)) * pow(1.0 - lit, 2.0) * BounceIntensity;
float outlines = saturate(1.0 - abs(edgeInPx - 0.3) / 1.2) + saturate(1.0 - edgeOutPx / 1.6);
float bodyA = BodyOpacity * (0.5 + 0.5 * fres);
float3 bodyRgb = GlassColor.rgb * (0.12 + 0.88 * diffuse);
float ringScratch = scratch * ScratchIntensity * (0.4 + 0.6 * diffuse);
float3 ringPm = bodyRgb * bodyA + glassWhite * (spec + rimReflect + ringScratch) + SpillColor.rgb * bounce;
float ringA = saturate(bodyA + spec + rimReflect + ringScratch + bounce + saturate(outlines) * OutlineDarkness);

// ---- light spill from both sides: the lit top left and the bright bounce at the bottom right
float spillDepth = (rIn - r) / max(SpillWidth * rIn, px);
float spillFall = pow(saturate(1.0 - spillDepth), 2.2);
float twoSided = max(lit * lit, 0.8 * (1.0 - lit) * (1.0 - lit));
float spillDir = lerp(1.0, 0.15 + 0.85 * twoSided, SpillDirectional);
float spillA = SpillIntensity * spillFall * spillDir;

float3 pm = ringPm * ringMask + SpillColor.rgb * spillA * paneMask;
float alpha = saturate(ringA * ringMask + spillA * paneMask);
return float4(pm / max(alpha, 0.0001), alpha);
"""

PANE_V2 = PRELUDE + SCRATCH + r"""
// ===== V2 pane: domed lens, cap crescent + bottom bounce from M_UI_GlassResourceIcon
float2 c = d / rIn;
float rn = saturate(length(c));
// turn the dome's cap crescent towards the HUD light (top left)
float capTurn = radians(CapAngle);
float2 cc = float2(c.x * cos(capTurn) - c.y * sin(capTurn), c.x * sin(capTurn) + c.y * cos(capTurn));
float capShape = saturate((0.86 - length(float2(cc.x / 1.18, (cc.y + 0.22) / 0.62))) / 0.04)
               * saturate((length(float2(cc.x / 1.05, (cc.y + 0.05) / 0.95)) - 0.78) / 0.06);
float cap = capShape * saturate(-(cc.y + 0.1) / 0.55) * CapIntensity;
float bounce = saturate(1.0 - abs(rn - 0.93) / 0.07) * pow(1.0 - lit, 2.0) * BounceIntensity;
float shadow = pow(saturate(1.0 - depthIn / max(InnerShadowWidth, 0.001)), 2.0) * InnerShadow;
float edgeness = saturate(1.0 - depthIn / 0.4);
float paneScratch = scratch * ScratchIntensity * lerp(1.0, edgeness, ScratchEdgeBias);
float highlight = cap + paneScratch;
float3 pm = GlassColor.rgb * GlassColor.a + glassWhite * highlight + GlassColor.rgb * bounce * 1.4;
float alpha = saturate(GlassColor.a + highlight + bounce + shadow);
return float4(pm / max(alpha, 0.0001), alpha * paneMask);
"""

# --------------------------------------------------------------------------------------------- V3: Rauchglas

BORDER_V3 = PRELUDE + FROST + SCRATCH + TUBE + r"""
// ===== V3 border: smoked, frosted ring with a warm side light, from M_UI_GlassPane (hairline rim, edge shadow, dust)
float wrap = saturate(dot(n, keyLight3) * 0.5 + 0.5);
float sideAngle = radians(SideLightAngle);
float2 sideDir = float2(cos(sideAngle), sin(sideAngle));
float side = pow(saturate(dot(outward, sideDir) * 0.5 + 0.5), SideLightPower);
float satin = pow(saturate(dot(n, halfVec)), 6.0) * SatinIntensity;
float rim = saturate(1.0 - abs(edgeOutPx - 1.5)) * (0.3 + 0.7 * lit) * RimIntensity;
float lip = saturate(1.0 - edgeOutPx / 1.5) * EdgeShadow + saturate(1.0 - abs(edgeInPx - 0.3) / 1.1) * EdgeShadow;
float ringFrost = frost * FrostIntensity * (0.45 + 0.55 * wrap);
float dustNoise = frac(sin(dot(floor(UV * 2.0 * pxPerUnit / 1.5), float2(12.9898, 78.233))) * 43758.5453);
float dust = step(0.985, dustNoise) * DustIntensity * (0.5 + 0.5 * ringT);
float ringScratch = scratch * ScratchIntensity;
float bodyA = SmokeColor.a * (0.75 + 0.25 * fres);
float3 bodyRgb = SmokeColor.rgb * (0.45 + 0.55 * wrap) + SpillColor.rgb * side * SideGlow * sin(ringT * 3.14159);
float highlight = satin + rim + ringFrost + ringScratch;
float3 ringPm = bodyRgb * bodyA + glassWhite * highlight + float3(0.55, 0.5, 0.42) * dust;
float ringA = saturate(bodyA + highlight + dust + lip);

// ---- warm spill thrown mostly from the lamp side
float spillDepth = (rIn - r) / max(SpillWidth * rIn, px);
float spillFall = pow(saturate(1.0 - spillDepth), 1.8);
float spillDir = lerp(1.0, 0.15 + 0.85 * side, SpillDirectional);
float spillA = SpillIntensity * spillFall * spillDir;

float3 pm = ringPm * ringMask + SpillColor.rgb * spillA * paneMask;
float alpha = saturate(ringA * ringMask + spillA * paneMask);
return float4(pm / max(alpha, 0.0001), alpha);
"""

PANE_V3 = PRELUDE + SCRATCH + STREAK + r"""
// ===== V3 pane: smoked glass, edge haze, dust and screen scratches from M_UI_GlassPane
float edgeness = saturate(1.0 - depthIn / 0.4);
float haze = pow(edgeness, 2.0) * HazeIntensity;
float shadow = pow(saturate(1.0 - depthIn / max(InnerShadowWidth, 0.001)), 2.0) * EdgeShadow;
float paneStreak = streak * StreakIntensity * (0.4 + 0.6 * edgeness);
float dustNoise = frac(sin(dot(floor(UV * 2.0 * pxPerUnit / 1.5), float2(12.9898, 78.233))) * 43758.5453);
float dust = step(0.993, dustNoise) * DustIntensity * edgeness;
float paneScratch = scratch * ScratchIntensity * lerp(1.0, edgeness, ScratchEdgeBias);
float highlight = paneStreak + paneScratch;
float tintA = SmokeColor.a + haze;
float3 pm = SmokeColor.rgb * tintA + glassWhite * highlight + float3(0.55, 0.5, 0.42) * dust;
float alpha = saturate(tintA + highlight + dust + shadow);
return float4(pm / max(alpha, 0.0001), alpha * paneMask);
"""

# --------------------------------------------------------------------------------------------- parameters

COMMON_SCRATCH = [("ScratchIntensity", 0.3), ("ScratchDensity", 22.0), ("ScratchCoverage", 0.45),
                  ("ScratchLength", 0.8), ("ScratchWidthPx", 0.8), ("ScratchSeed", 3.0)]

# (scalars, vectors) per material; first scalar is always InnerRadius (set by C++ at runtime)
SPECS = {
    "Border_V1": dict(
        code=BORDER_V1, source="M_UI_MiniMapGlass",
        scalars=[("InnerRadius", 0.925), ("FresnelPower", 2.2), ("RimIntensity", 0.6), ("RimWidthPx", 1.5),
                 ("InnerShadow", 0.35), ("SheenIntensity", 0.14), ("StreakIntensity", 0.18), ("StreakAngle", 38.0),
                 ("StreakWidth", 0.1), ("StreakOffset", -0.18), ("FrostIntensity", 0.1), ("FrostScale", 14.0)]
                + COMMON_SCRATCH + [("SpillIntensity", 0.14), ("SpillWidth", 0.1), ("SpillDirectional", 0.5)],
        vectors=[("EdgeTint", (0.78, 0.84, 0.9, 0.22)), ("SpillColor", (1.0, 0.97, 0.92, 1.0))]),
    "Pane_V1": dict(
        code=PANE_V1, source="M_UI_MiniMapGlass",
        scalars=[("InnerRadius", 0.925), ("InnerShadow", 0.3), ("InnerShadowWidth", 0.04), ("StreakIntensity", 0.05),
                 ("StreakAngle", 38.0), ("StreakWidth", 0.12), ("StreakOffset", -0.2), ("CrescentIntensity", 0.08),
                 ("SkyIntensity", 0.02), ("FrostIntensity", 0.05), ("FrostScale", 7.0), ("FrostEdgeBias", 0.8),
                 ("ScratchIntensity", 0.16), ("ScratchDensity", 11.0), ("ScratchCoverage", 0.45),
                 ("ScratchLength", 0.8), ("ScratchWidthPx", 0.8), ("ScratchEdgeBias", 0.75), ("ScratchSeed", 3.0)],
        vectors=[("GlassTint", (0.78, 0.84, 0.9, 0.015))]),
    "Border_V2": dict(
        code=BORDER_V2, source="M_UI_GlassResourceIcon",
        scalars=[("InnerRadius", 0.925), ("BevelStrength", 1.8), ("BodyOpacity", 0.6), ("Gloss", 16.0),
                 ("SpecIntensity", 1.2), ("RimIntensity", 0.6), ("RimWidthPx", 1.2), ("BounceIntensity", 0.8),
                 ("OutlineDarkness", 0.6)]
                + [("ScratchIntensity", 0.18), ("ScratchDensity", 22.0), ("ScratchCoverage", 0.4),
                   ("ScratchLength", 0.8), ("ScratchWidthPx", 0.8), ("ScratchSeed", 5.0)]
                + [("SpillIntensity", 0.18), ("SpillWidth", 0.12), ("SpillDirectional", 0.7)],
        vectors=[("GlassColor", (0.5, 0.53, 0.55, 1.0)), ("SpillColor", (1.0, 0.95, 0.85, 1.0))]),
    "Pane_V2": dict(
        code=PANE_V2, source="M_UI_GlassResourceIcon",
        scalars=[("InnerRadius", 0.925), ("CapIntensity", 0.09), ("CapAngle", -35.0), ("BounceIntensity", 0.06),
                 ("InnerShadow", 0.35), ("InnerShadowWidth", 0.05), ("ScratchIntensity", 0.12),
                 ("ScratchDensity", 11.0), ("ScratchCoverage", 0.4), ("ScratchLength", 0.8), ("ScratchWidthPx", 0.8),
                 ("ScratchEdgeBias", 0.8), ("ScratchSeed", 5.0)],
        vectors=[("GlassColor", (0.62, 0.66, 0.68, 0.01))]),
    "Border_V3": dict(
        code=BORDER_V3, source="M_UI_GlassPane",
        scalars=[("InnerRadius", 0.925), ("BevelStrength", 0.9), ("SatinIntensity", 0.12), ("RimIntensity", 0.35),
                 ("EdgeShadow", 0.4), ("FrostIntensity", 0.14), ("FrostScale", 40.0), ("DustIntensity", 0.35),
                 ("SideLightAngle", 200.0), ("SideLightPower", 2.0), ("SideGlow", 2.0)]
                + [("ScratchIntensity", 0.22), ("ScratchDensity", 26.0), ("ScratchCoverage", 0.45),
                   ("ScratchLength", 0.9), ("ScratchWidthPx", 0.7), ("ScratchSeed", 19.0)]
                + [("SpillIntensity", 0.2), ("SpillWidth", 0.14), ("SpillDirectional", 0.8)],
        vectors=[("SmokeColor", (0.13, 0.115, 0.1, 0.72)), ("SpillColor", (1.0, 0.72, 0.42, 1.0))]),
    "Pane_V3": dict(
        code=PANE_V3, source="M_UI_GlassPane",
        scalars=[("InnerRadius", 0.925), ("HazeIntensity", 0.1), ("EdgeShadow", 0.3), ("InnerShadowWidth", 0.045),
                 ("StreakIntensity", 0.04), ("StreakAngle", 45.0), ("StreakWidth", 0.16), ("StreakOffset", -0.22),
                 ("DustIntensity", 0.3), ("ScratchIntensity", 0.18), ("ScratchDensity", 9.0),
                 ("ScratchCoverage", 0.55), ("ScratchLength", 0.9), ("ScratchWidthPx", 0.8),
                 ("ScratchEdgeBias", 0.55), ("ScratchSeed", 19.0)],
        vectors=[("SmokeColor", (0.16, 0.14, 0.12, 0.02))]),
}


def master_name(key):
    kind, ver = key.split("_")
    return "M_MiniMapRound%s_%s" % (kind, ver)


def instance_name(key):
    kind, ver = key.split("_")
    return "MI_MiniMapRound%s_%s" % (kind, ver)


MEL = unreal.MaterialEditingLibrary

PREVIEW_CODE = r"""
// 0 = colour (straight), 1 = alpha as grey, 2 = flat sentinel (proves the shader is compiled, not the fallback)
if (Channel > 1.5) return float3(0.25, 0.5, 0.75);
if (Channel > 0.5) return Glass.aaa;
return Glass.rgb;
"""


def _connect(a, a_out, b, b_in):
    ok = MEL.connect_material_expressions(a, a_out, b, b_in)
    if not ok:
        raise RuntimeError("connect failed %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def create_material(package_path, name, spec, preview=False, description=""):
    """Build one material: a Custom node holding the spec's HLSL, its parameters wired in, output masked to
    emissive + opacity (UI domain, translucent) or, for a preview twin, to emissive through a channel switch
    (Surface, unlit, opaque) so colour and alpha can be read back from a render target separately."""
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset(name, package_path, unreal.Material, unreal.MaterialFactoryNew())
    if preview:
        mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_SURFACE)
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    else:
        mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)

    custom = MEL.create_material_expression(mat, unreal.MaterialExpressionCustom, -400, 0)
    custom.set_editor_property("code", spec["code"])
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    custom.set_editor_property("description", description or "RoundGlass")
    names = ["UV"] + [n for n, _ in spec["scalars"]] + [n for n, _ in spec["vectors"]]
    inputs = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        inputs.append(ci)
    custom.set_editor_property("inputs", inputs)

    uv = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -800, -200)
    _connect(uv, "", custom, "UV")
    y = -120
    for n, v in spec["scalars"]:
        p = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -800, y)
        p.set_editor_property("parameter_name", n)
        p.set_editor_property("default_value", float(v))
        p.set_editor_property("group", "RoundGlass" if n != "InnerRadius" else "Runtime")
        _connect(p, "", custom, n)
        y += 70
    for n, v in spec["vectors"]:
        p = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -1100, y)
        p.set_editor_property("parameter_name", n)
        p.set_editor_property("default_value", unreal.LinearColor(*v))
        p.set_editor_property("group", "RoundGlass")
        # a vector parameter reaches a Custom node as float3: append its alpha to pass float4
        app = MEL.create_material_expression(mat, unreal.MaterialExpressionAppendVector, -900, y)
        _connect(p, "", app, "A")
        _connect(p, "A", app, "B")
        _connect(app, "", custom, n)
        y += 140

    if preview:
        ch = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -400, 400)
        ch.set_editor_property("parameter_name", "PreviewChannel")
        ch.set_editor_property("default_value", 2.0)
        pv = MEL.create_material_expression(mat, unreal.MaterialExpressionCustom, -150, 0)
        pv.set_editor_property("code", PREVIEW_CODE)
        pv.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
        pins = []
        for n in ("Glass", "Channel"):
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", n)
            pins.append(ci)
        pv.set_editor_property("inputs", pins)
        _connect(custom, "", pv, "Glass")
        _connect(ch, "", pv, "Channel")
        MEL.connect_material_property(pv, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    else:
        rgb = MEL.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -150, -40)
        rgb.set_editor_property("r", True)
        rgb.set_editor_property("g", True)
        rgb.set_editor_property("b", True)
        rgb.set_editor_property("a", False)
        alpha = MEL.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -150, 60)
        alpha.set_editor_property("r", False)
        alpha.set_editor_property("g", False)
        alpha.set_editor_property("b", False)
        alpha.set_editor_property("a", True)
        _connect(custom, "", rgb, "")
        _connect(custom, "", alpha, "")
        MEL.connect_material_property(rgb, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        MEL.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(mat)
    return mat

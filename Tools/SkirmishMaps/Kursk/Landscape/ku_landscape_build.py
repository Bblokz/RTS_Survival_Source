"""Builds the SK_Kursk landscape material: M_LS_Kursk, MI_LS_Kursk, six layer infos and the generated stubble textures, all
in /Game/RTS_Survival/Materials/ground/Landscape/Kursk. Guide: Source/Docs/Landscape/KurskLandscape.md.

Runs inside a headless editor (exec the file); prints RESULT ku_landscape_build OK / FAIL <why>. Running it again rebuilds the
master in place and keeps the instance's overrides. The shared MF_RTS_LS_* functions are only called.
Afterwards, in the same Python session: write_fields([...]) for old ploughland, enable_grass() for dry tufts.
Without an editor the module only offers its tables: ku_landscape_preview.py renders the same maths from them, so a change to
the graph in build() belongs in that script's material() too.
"""
import importlib
import math
import os
import sys
import traceback

try:
    import unreal
except ImportError:
    unreal = None  # ku_landscape_preview.py imports the tables below without an editor

KU_DIR = "/Game/RTS_Survival/Materials/ground/Landscape/Kursk"
TEX_SOURCE = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Kursk/agents/landscape/tex"
LUMA = (0.299, 0.587, 0.114)

# key: (texture, sRGB colour?). Every texture is bound once, under one parameter name, however many layers read it.
AIRPORT = "/Game/MilitaryAirport/Landscape/LandscapeTextures/"
CASTLE = "/Game/RTS_Survival/Materials/ground/Landscape/CastleGrassDesertDry/Textures/"
BURNT = "/Game/Megascans/Surfaces/Burnt_Forest_Floor_uhwpehcdy/"
TEXTURES = {
    "thatch_d": (AIRPORT + "T_Grass_b_BaseColor_Height", True),
    "thatch_n": (AIRPORT + "T_Grass_b_Normal", False),
    "mat_d": ("/Game/Megascans/Surfaces/Dried_Grass_wjcpehl/T_Dried_Grass_wjcpehl_2K_D", True),
    "mud_d": ("/Game/MillitaryBase/Landscape/Textures/T_brown_mud_Color", True),
    "mud_n": ("/Game/MillitaryBase/Landscape/Textures/T_brown_mud_Normal", False),
    "stubble_d": (KU_DIR + "/Textures/T_KU_Stubble_D", True),
    "stubble_n": (KU_DIR + "/Textures/T_KU_Stubble_N", False),
    "chalk_d": (CASTLE + "T_Ground_Desert_Near_01_BC", True),
    "chalk_n": (CASTLE + "T_Ground_Desert_Near_01_N", False),
    "burnt_d": (BURNT + "T_Burnt_Forest_Floor_uhwpehcdy_4K_D", True),
    "burnt_n": (BURNT + "T_Burnt_Forest_Floor_uhwpehcdy_4K_N", False),
    "noise": ("/Game/RTS_Survival/Textures/Noise/T_RTS_PackedNoise", False),
    "brush": (KU_DIR + "/Textures/T_KU_BrushNoise", False),        # R torn, G bristle along U, B clods, A crust plates
}

LAYERS = ["KU_DeadSteppe", "KU_Chernozem", "KU_Stubble", "KU_Chalk", "KU_WetMud", "KU_Ash"]
STAINS = ["KU_Chernozem", "KU_Chalk", "KU_WetMud", "KU_Ash"]        # grounds that stain the grass and stubble beside them
STUBBLE_ROWS = 8            # drill rows per T_KU_Stubble tile
FURROW_SPACING_M = 1.1      # ridge to ridge in the old ploughland (FieldFurrows)

# name: (default, group, what it does). Lengths in metres. A tuple is a colour (vector parameter).
P = {
    # shared noise; tile sizes, the visible features are about 1/8 of the tile
    "KU_NoiseLarge": (900.0, "Global", "macro noise tile: patches of about 110 m"),
    "KU_NoiseMid": (95.0, "Global", "medium noise tile: patches of about 12 m"),
    "KU_NoiseFine": (27.0, "Global", "fine noise tile: features of about 3.4 m and finer grain"),
    "KU_NoiseFineYaw": (37.0, "Global", "degrees: the fine noise is turned, so its repeat never lines up with the tiles"),
    "KU_MacroScale": (0.31, "Global", "size ratio of the tile sample to its larger, turned copy"),
    "KU_MacroBlendMin": (0.35, "Global", "least share of the larger copy"),
    "KU_MacroBlendMax": (0.8, "Global", "most share of the larger copy"),
    "KU_EdgeNoiseMid": (0.7, "Global", "layer edges wander: medium noise"),
    "KU_EdgeNoiseFine": (0.95, "Global", "layer edges fray: fine noise"),
    "KU_BrushTile": (17.0, "Brush", "size of the brush noise that breaks each layer's edge in its own way"),
    "KU_BrushEdge": (1.0, "Brush", "how far the brush noise pushes the edges"),
    "KU_StainGain": (3.6, "Brush", "how soon a thin coat of another ground stains the grass and stubble"),
    "KU_Stain_Chernozem": ((0.80, 0.76, 0.72), "Brush", "earth trodden into the grass"),
    "KU_Stain_Chalk": ((1.24, 1.24, 1.22), "Brush", "chalk dust on the grass"),
    "KU_Stain_WetMud": ((0.66, 0.72, 0.60), "Brush", "damp, rank grass by the water"),
    "KU_Stain_Ash": ((0.62, 0.60, 0.60), "Brush", "soot on the grass"),
    "KU_Specular": (0.35, "Global", ""),
    "KU_MacroValue": (0.30, "Macro", "brightness change over about 110 m"),
    "KU_AspectValue": (0.10, "Macro", "windward slopes brighter, lee slopes darker"),
    "KU_AspectGain": (5.0, "Macro", "how fast a slope counts as windward or lee"),
    "KU_MacroCool": ((0.93, 0.98, 1.04), "Macro", "cool end of the macro hue"),
    "KU_MacroWarm": ((1.05, 1.0, 0.93), "Macro", "warm end of the macro hue"),
    "KU_SlopeMin": (0.07, "Relief", "tangent of the slope where ground starts to count as steep (4 deg)"),
    "KU_SlopeMax": (0.25, "Relief", "tangent of the slope that is fully steep (14 deg)"),
    "KU_HighStart": (4.0, "Relief", "height where the hill crown tint starts"),
    "KU_HighEnd": (15.0, "Relief", "height where the hill crown tint is full"),
    "KU_LowStart": (-0.3, "Relief", "height below which valley ground darkens"),
    "KU_LowEnd": (-1.8, "Relief", "height where the valley tint is full"),
    "KU_HighTint": ((1.12, 1.09, 1.05), "Relief", "bleached grass on crowns and windward slopes"),
    "KU_LowTint": ((0.80, 0.82, 0.72), "Relief", "rank, darker grass in the river valleys"),
    "KU_WindYaw": (28.0, "Wind", "degrees: direction the dead grass is combed"),
    "KU_CombLength": (270.0, "Wind", "comb noise tile along the wind"),
    "KU_CombWidth": (37.0, "Wind", "comb noise tile across the wind"),
    "KU_CombWarp": (0.16, "Wind", "how much the combed swaths bend"),
    "KU_CombColor": (0.26, "Wind", "brightness change between swaths"),
    "KU_CombPatch": (1.6, "Wind", "how much the combing comes and goes with the medium noise"),
    "KU_CombNormal": (0.55, "Wind", "how far swaths lean (catches the low sun)"),
    # KU_DeadSteppe
    "KU_DeadSteppe_Tile": (3.6, "KU_DeadSteppe", ""),
    "KU_DeadSteppe_Tint": ((3.15, 3.15, 2.7), "KU_DeadSteppe", "ash-blond thatch"),
    "KU_DeadSteppe_Desat": (0.57, "KU_DeadSteppe", ""),
    "KU_DeadSteppe_Contrast": (0.55, "KU_DeadSteppe", "extra contrast of the thatch texture (it averages out from the RTS camera)"),
    "KU_DeadSteppe_Clamp": (0.17, "KU_DeadSteppe", "cuts the texture's few white twigs, which show the tiling"),
    "KU_TuftColor": (0.30, "KU_DeadSteppe", "brightness change between tussocks (fine noise)"),
    "KU_SteppeMat_Tile": (5.3, "KU_DeadSteppe", "laid grass mat"),
    "KU_SteppeMat_Tint": ((2.25, 2.3, 2.05), "KU_DeadSteppe", "laid grass mat"),
    "KU_SteppeMat_Amount": (0.75, "KU_DeadSteppe", "how much laid mat shows in the swaths"),
    "KU_ThinSlope": (0.42, "KU_DeadSteppe", "thatch thins on slopes"),
    "KU_ThinNoise": (1.35, "KU_DeadSteppe", "thatch thins in patches drawn out along the wind"),
    "KU_ThinTexture": (3.0, "KU_DeadSteppe", "the thatch texture's dark gaps open first"),
    "KU_ThinBias": (0.24, "KU_DeadSteppe", "overall share of open soil"),
    "KU_ThinMax": (0.7, "KU_DeadSteppe", "most soil a thin patch shows"),
    "KU_ThinSoilGain": (1.8, "KU_DeadSteppe", "soil between the grass is dustier than torn soil"),
    "KU_DeadSteppe_Rough": (0.88, "KU_DeadSteppe", ""),
    "KU_SteppeLaid_Rough": (0.62, "KU_DeadSteppe", "laid grass has a sheen in low sun"),
    "KU_DeadSteppe_Normal": (0.9, "KU_DeadSteppe", ""),
    "KU_DeadSteppe_LumaMid": (0.071, "KU_DeadSteppe", "median luminance of the texture"),
    "KU_DeadSteppe_HeightContrast": (5.0, "KU_DeadSteppe", ""),
    "KU_DeadSteppe_HeightOffset": (0.05, "KU_DeadSteppe", ""),
    # KU_Chernozem
    "KU_Chernozem_Tile": (4.4, "KU_Chernozem", ""),
    "KU_Chernozem_Tint": ((0.24, 0.23, 0.215), "KU_Chernozem", "black earth"),
    "KU_Chernozem_Desat": (0.65, "KU_Chernozem", ""),
    "KU_Chernozem_DryTint": ((1.7, 1.62, 1.5), "KU_Chernozem", "dried clod tops"),
    "KU_Chernozem_DryGain": (4.0, "KU_Chernozem", ""),
    "KU_Chernozem_Rough": (0.86, "KU_Chernozem", ""),
    "KU_Chernozem_Normal": (1.25, "KU_Chernozem", ""),
    "KU_Chernozem_LumaMid": (0.069, "KU_Chernozem", ""),
    "KU_Chernozem_HeightContrast": (6.0, "KU_Chernozem", ""),
    "KU_Chernozem_HeightOffset": (0.0, "KU_Chernozem", ""),
    # KU_Stubble
    "KU_StubbleField0": ((-88.8, 169.1, 6.0), "KU_Stubble", "centre x, y (m) and row yaw (degrees) of a stubble field and of its half-turn twin"),
    "KU_StubbleField1": ((26.2, -318.3, -6.0), "KU_Stubble", "the nearest field of the three picks the row direction"),
    "KU_StubbleField2": ((154.1, -248.8, 17.0), "KU_Stubble", ""),
    "KU_Stubble_Tile": (6.0, "KU_Stubble", "8 rows per tile"),
    "KU_Stubble_Tint": ((1.0, 0.98, 0.92), "KU_Stubble", ""),
    "KU_Stubble_Desat": (0.35, "KU_Stubble", ""),
    "KU_Stubble_Rough": (1.0, "KU_Stubble", "times the texture's roughness"),
    "KU_Stubble_Normal": (1.0, "KU_Stubble", ""),
    "KU_Stubble_LumaMid": (0.052, "KU_Stubble", ""),
    "KU_Stubble_HeightContrast": (3.0, "KU_Stubble", ""),
    "KU_Stubble_HeightOffset": (0.0, "KU_Stubble", ""),
    "KU_BurnLength": (260.0, "KU_Stubble", "fire tongue tile along the rows"),
    "KU_BurnWidth": (42.0, "KU_Stubble", "fire tongue tile across the rows"),
    "KU_BurnMin": (0.40, "KU_Stubble", "lower = more burnt"),
    "KU_BurnMax": (0.62, "KU_Stubble", ""),
    "KU_BurnAmount": (0.92, "KU_Stubble", ""),
    "KU_BurnRowShow": (0.16, "KU_Stubble", "charred rows still show"),
    "KU_Char_Tint": ((0.85, 0.82, 0.80), "KU_Stubble", ""),
    # KU_Chalk
    "KU_Chalk_Tile": (6.4, "KU_Chalk", ""),
    "KU_Chalk_Tint": ((1.5, 1.44, 1.33), "KU_Chalk", ""),
    "KU_Chalk_Desat": (0.80, "KU_Chalk", ""),
    "KU_Chalk_BlackPoint": (0.04, "KU_Chalk", ""),
    "KU_Chalk_Contrast": (1.6, "KU_Chalk", ""),
    "KU_Chalk_SoilShow": (0.5, "KU_Chalk", "dark soil in the seams between chalk scabs"),
    "KU_Chalk_SoilMin": (0.50, "KU_Chalk", "higher = less soil"),
    "KU_Chalk_SoilMax": (0.66, "KU_Chalk", ""),
    "KU_Chalk_EdgeNoise": (1.4, "KU_Chalk", "times the shared edge noise: chalk breaks into scabs, never a haze"),
    "KU_Chalk_SlopeBleed": (0.4, "KU_Chalk", "a thin paint shows on steep ground, hides on level ground"),
    "KU_Chalk_Rough": (0.90, "KU_Chalk", ""),
    "KU_Chalk_Normal": (1.0, "KU_Chalk", ""),
    "KU_Chalk_LumaMid": (0.231, "KU_Chalk", ""),
    "KU_Chalk_HeightContrast": (3.0, "KU_Chalk", ""),
    "KU_Chalk_HeightOffset": (0.1, "KU_Chalk", ""),
    # KU_WetMud
    "KU_WetMud_Tile": (6.5, "KU_WetMud", ""),
    "KU_WetMud_Tint": ((0.42, 0.38, 0.33), "KU_WetMud", ""),
    "KU_WetMud_Desat": (0.35, "KU_WetMud", ""),
    "KU_WetMud_Darken": (0.55, "KU_WetMud", "in the wet hollows"),
    "KU_WetMud_PoolMin": (0.045, "KU_WetMud", "texture luminance of a fully wet hollow"),
    "KU_WetMud_PoolMax": (0.085, "KU_WetMud", "texture luminance of drying ground"),
    "KU_WetMud_Rough": (0.60, "KU_WetMud", ""),
    "KU_WetMud_PoolRough": (0.30, "KU_WetMud", ""),
    "KU_WetMud_Normal": (1.0, "KU_WetMud", ""),
    "KU_WetMud_LumaMid": (0.069, "KU_WetMud", ""),
    "KU_WetMud_HeightContrast": (6.0, "KU_WetMud", ""),
    "KU_WetMud_HeightOffset": (-0.05, "KU_WetMud", ""),
    # KU_Ash
    "KU_Ash_Tile": (5.0, "KU_Ash", ""),
    "KU_Ash_Tint": ((1.15, 1.12, 1.08), "KU_Ash", ""),
    "KU_Ash_Desat": (0.70, "KU_Ash", ""),
    "KU_Ash_PaleColor": ((0.20, 0.19, 0.175), "KU_Ash", "blown ash"),
    "KU_Ash_PaleAmount": (0.15, "KU_Ash", ""),
    "KU_Ash_RadixiteTint": ((1.0, 1.18, 0.55), "KU_Ash", "faint blight stain"),
    "KU_Ash_Radixite": (0.15, "KU_Ash", ""),
    "KU_Ash_Rough": (0.92, "KU_Ash", ""),
    "KU_Ash_Normal": (0.9, "KU_Ash", ""),
    "KU_Ash_LumaMid": (0.026, "KU_Ash", ""),
    "KU_Ash_HeightContrast": (8.0, "KU_Ash", ""),
    "KU_Ash_HeightOffset": (0.0, "KU_Ash", ""),
    "KU_FurrowSoil": ((0.050, 0.044, 0.038), "Shared functions", "bare soil handed to FieldFurrows and WetRuts"),
}
# Parameters of the shared functions, set on MI_LS_Kursk only.
MI_SCALARS = {"TankTrailStrength": 1.0, "Furrow_SoilAmount": 0.55, "Furrow_SoilBrightness": 1.0, "Furrow_Depth": 10.0,
              "Blight_TintAmount": 0.15, "Blight_Darken": 0.8}


# ================================================================================================================ editor

MAT_NAME, MI_NAME = "M_LS_Kursk", "MI_LS_Kursk"
MAT_PATH, MI_PATH = KU_DIR + "/" + MAT_NAME, KU_DIR + "/" + MI_NAME
DATA_DIR = KU_DIR + "/DATA"
FUNCTIONS = "/Game/RTS_Survival/Materials/ground/Landscape/Functions/MF_RTS_LS_"
GRASS_TYPE = "/Game/RTS_Survival/Blueprints/Environment/GroundFoliage/Grass/LGT_Trains_Dry"
DEBUG_COLORS = {"KU_DeadSteppe": (0.75, 0.65, 0.40), "KU_Chernozem": (0.10, 0.08, 0.06), "KU_Stubble": (0.85, 0.55, 0.10),
                "KU_Chalk": (0.90, 0.90, 0.85), "KU_WetMud": (0.15, 0.25, 0.40), "KU_Ash": (0.45, 0.15, 0.45)}
SWITCHES_ON = ["LS_TankTrails", "LS_GroundDetail", "LS_RadixiteBlight"]    # LS_GroundGrass stays off: enable_grass()
# How far tank ruts press into each layer (MF_RTS_LS_TankTrails SoftGround).
SOFTNESS = {"KU_DeadSteppe": 0.8, "KU_Chernozem": 1.0, "KU_Stubble": 1.0, "KU_Chalk": 0.25, "KU_WetMud": 1.0, "KU_Ash": 1.0}
MAX_FIELDS, FIELD_MARGIN_CM = 10, 60.0      # as ls_detail_build.py
ENGINE_SRVS, SRV_LIMIT, SRV_TARGET = 21, 64, 40

STUBBLE_YAW_HLSL = """float3 Fields[3] = {F0, F1, F2};
float best = 1.0e9;
float yaw = 0.0;
[unroll] for (int i = 0; i < 3; i++)
{
    float2 a = XY - Fields[i].xy;
    float2 b = XY + Fields[i].xy;
    float d = min(dot(a, a), dot(b, b));
    yaw = d < best ? Fields[i].z : yaw;
    best = min(best, d);
}
float s, c;
sincos(radians(yaw), s, c);
return float2(c, s);"""

G = None            # ls_graph, imported by run()
_section = {}       # where the next nodes go
_textures = {}


# ---- a small expression language: the graph below reads like material() in ku_landscape_preview.py, line for line

class E:
    """A node output. Arithmetic with another E or a number makes the node for it; [..] picks channels."""

    def __init__(self, node, out="", column=0):
        self.node, self.out, self.column = node, out, column

    def __add__(self, o): return binary("Add", self, o)
    def __radd__(self, o): return binary("Add", o, self)
    def __sub__(self, o): return binary("Subtract", self, o)
    def __rsub__(self, o): return binary("Subtract", o, self)
    def __mul__(self, o): return binary("Multiply", self, o)
    def __rmul__(self, o): return binary("Multiply", o, self)
    def __truediv__(self, o): return binary("Divide", self, o)
    def __rtruediv__(self, o): return binary("Divide", o, self)
    def __neg__(self): return binary("Multiply", self, -1.0)

    def pin(self, name):
        return E(self.node, name, self.column)


HEIGHTS = {"TextureSample": 260, "TextureSampleParameter2D": 300, "VectorParameter": 220, "MakeMaterialAttributes": 420,
           "BreakMaterialAttributes": 420, "Custom": 260, "Constant3Vector": 180, "LinearInterpolate": 150,
           "SmoothStep": 150, "RuntimeVirtualTextureOutput": 260, "LandscapeLayerBlend": 480}


def section(title, x, y, color=None, group=""):
    """Starts a block of the graph. Nodes stack downwards in the column of their depth; close_section() frames them."""
    _section.update(title=title, x=x, y=y, rows={}, color=color or G.EFFECT_COLOR, params={})
    G.begin(G._target, "", group)


def close_section():
    rows = _section["rows"]
    width = (max(rows) + 1) * 230 + 80
    G.comment(_section["title"], _section["x"] - 60, _section["y"] - 120, width, max(rows.values()) + 170, _section["color"])
    return _section["x"] + width + 100


def node(cls, column, **props):
    rows = _section["rows"]
    y = rows.get(column, 0)
    rows[column] = y + HEIGHTS.get(cls, 120)
    return G.N(cls, _section["x"] + column * 230, _section["y"] + y, **props)


def make(cls, inputs, **props):
    """A node one column right of its furthest input; inputs = {pin: E}."""
    column = 1 + max([e.column for e in inputs.values()] or [-1])
    n = node(cls, column, **props)
    for pin, e in inputs.items():
        G.C(e.node, e.out, n, pin)
    return E(n, "", column)


def binary(cls, a, b):
    """Numbers go into the node's own constants."""
    inputs, props = {}, {}
    for pin, value in (("A", a), ("B", b)):
        if isinstance(value, E):
            inputs[pin] = value
        else:
            props["const_" + pin.lower()] = float(value)
    return make(cls, inputs, **props)


def p(name):
    """The parameter of table P; one node per section."""
    if name not in _section["params"]:
        value, group, note = P[name]
        common = dict(parameter_name=name, group="KU " + group, sort_priority=list(P).index(name))
        if note:
            common["desc"] = note
        if isinstance(value, tuple):
            n = node("VectorParameter", 0, default_value=unreal.LinearColor(value[0], value[1], value[2], 1.0), **common)
        else:
            n = node("ScalarParameter", 0, default_value=value, **common)
        _section["params"][name] = E(n, "", 0)
    return _section["params"][name]


def lerp(a, b, t):
    inputs, props = {}, {}
    for pin, prop, value in (("A", "const_a", a), ("B", "const_b", b), ("Alpha", "const_alpha", t)):
        if isinstance(value, E):
            inputs[pin] = value
        else:
            props[prop] = float(value)
    return make("LinearInterpolate", inputs, **props)


def sstep(lo, hi, x):
    inputs, props = {"Value": x}, {}
    for pin, prop, value in (("Min", "const_min", lo), ("Max", "const_max", hi)):
        if isinstance(value, E):
            inputs[pin] = value
        else:
            props[prop] = float(value)
    return make("SmoothStep", inputs, **props)


def sat(x): return make("Saturate", {"": x})
def clamp(x, lo, hi): return make("Clamp", {"": x}, min_default=float(lo), max_default=float(hi))
def one_minus(x): return make("OneMinus", {"": x})
def maximum(a, b): return binary("Max", a, b)
def minimum(a, b): return binary("Min", a, b)
def sind(x): return make("Sine", {"": x}, period=360.0)
def cosd(x): return make("Cosine", {"": x}, period=360.0)
def desat(c, k): return make("Desaturation", {"": c, "Fraction": k}, luminance_factors=unreal.LinearColor(*LUMA, 0.0))
def append(a, b): return make("AppendVector", {"A": a, "B": b})
def pick(x, channels): return make("ComponentMask", {"": x}, r="R" in channels, g="G" in channels, b="B" in channels, a="A" in channels)


def luma(c):
    return make("DotProduct", {"A": c, "B": make("Constant3Vector", {}, constant=unreal.LinearColor(*LUMA, 0.0))})


def sampler_type(tex):
    """The sampler type the texture's own settings need: a mismatch is a compile error."""
    compression, srgb = tex.get_editor_property("compression_settings"), tex.get_editor_property("srgb")
    T, ST = unreal.TextureCompressionSettings, unreal.MaterialSamplerType
    if compression == T.TC_NORMALMAP:
        return ST.SAMPLERTYPE_NORMAL
    if compression == T.TC_MASKS:
        return ST.SAMPLERTYPE_MASKS
    return ST.SAMPLERTYPE_COLOR if srgb else ST.SAMPLERTYPE_LINEAR_COLOR


def sample(key, u, v):
    """A sample on the shared wrap sampler. The noise is a plain sample, as in the shared functions, so that all of
    them bind it once; the others are texture parameters KU_Tex_<key>."""
    props = dict(texture=_textures[key], sampler_type=sampler_type(_textures[key]),
                 sampler_source=unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
    if key == "noise":
        return make("TextureSample", {"UVs": append(u, v)}, **props)
    return make("TextureSampleParameter2D", {"UVs": append(u, v)}, parameter_name="KU_Tex_" + key, group="KU Textures", **props)


# ---- the graph

def build(material):
    G.begin(material, "", "")
    X, Y = -9000, -6000

    # 1 -- shared values. Every value lives in world metres.
    section("1  Shared: world metres, three noise octaves, wind-combed swaths, relief (slope, height, aspect), edge jitter. "
            "No camera distance anywhere: the RVT caches this.", X, Y, G.INPUT_COLOR)
    world = E(node("WorldPosition", 0), "", 0)
    metres = make("TruncateLWC", {"": world}) * 0.01
    x, y, z = pick(metres, "R"), pick(metres, "G"), pick(metres, "B")
    n_large = sample("noise", x / p("KU_NoiseLarge"), y / p("KU_NoiseLarge"))
    n_mid = sample("noise", x / p("KU_NoiseMid") + 0.37, y / p("KU_NoiseMid") + 0.61)
    cf, sf = cosd(p("KU_NoiseFineYaw")), sind(p("KU_NoiseFineYaw"))
    n_fine = sample("noise", (x * cf - y * sf) / p("KU_NoiseFine"), (x * sf + y * cf) / p("KU_NoiseFine"))
    ca, sa = cosd(p("KU_WindYaw")), sind(p("KU_WindYaw"))
    along, across = x * ca + y * sa, y * ca - x * sa
    warp = (n_mid.pin("G") - 0.5) * p("KU_CombWarp")
    comb = sample("noise", along / p("KU_CombLength"), across / p("KU_CombWidth") + warp)
    combed = sat((n_mid.pin("G") - 0.5) * p("KU_CombPatch") + 0.5)
    comb_v = (comb.pin("G") - 0.5) * 2.0 * combed
    nv = E(node("VertexNormalWS", 0), "", 0)
    nx, ny, nz = pick(nv, "R"), pick(nv, "G"), pick(nv, "B")
    slope = make("SquareRoot", {"": nx * nx + ny * ny}) / maximum(nz, 0.05)
    steep = sstep(p("KU_SlopeMin"), p("KU_SlopeMax"), slope)
    high = sstep(p("KU_HighStart"), p("KU_HighEnd"), z)
    low = one_minus(sstep(p("KU_LowEnd"), p("KU_LowStart"), z))
    windward = clamp(-(nx * ca + ny * sa) * p("KU_AspectGain"), -1, 1)
    jitter = (n_mid.pin("R") - 0.5) * p("KU_EdgeNoiseMid") + (n_fine.pin("R") - 0.5) * p("KU_EdgeNoiseFine")
    mix = lerp(p("KU_MacroBlendMin"), p("KU_MacroBlendMax"), n_mid.pin("B"))
    brush = sample("brush", x / p("KU_BrushTile"), y / p("KU_BrushTile"))
    wind_thread = sample("brush", along / p("KU_BrushTile"), across / p("KU_BrushTile")).pin("G")

    def push(channel, amount=1.0):
        """The brush's say in a layer's height: each ground breaks at its edge in its own way."""
        return (channel - 0.5) * p("KU_BrushEdge") * amount
    coat = {n: E(node("LandscapeLayerSample", 0, parameter_name=n, preview_weight=0.0), "", 0) for n in STAINS}
    stain = None
    for n in STAINS:                                # a thin coat of another ground does not show as ground: it stains the grass
        t = lerp(1.0, p("KU_Stain_" + n[3:]), sat(coat[n] * p("KU_StainGain") * (brush.pin("R") * 0.9 + 0.55)))
        stain = t if stain is None else stain * t
    LX = close_section()

    def two_scale(key, tile, k):
        """The tile sample, and its mix with a turned, larger sample of the same texture."""
        t1 = sample(key, x / tile, y / tile)
        big = tile / p("KU_MacroScale")
        t2 = sample(key, (x * 0.8 - y * 0.6) / big + 0.37 * k, (x * 0.6 + y * 0.8) / big)
        return t1.pin("RGB"), lerp(t1.pin("RGB"), t2.pin("RGB"), mix)

    def tangent(key, u, v, strength):
        t = sample(key, u, v).pin("RGB")
        if sampler_type(_textures[key]) != unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL:
            t = t * 2.0 - 1.0
        return t * append(append(strength, strength), make("Constant", {}, r=1.0))

    def height(name, t1, jit):
        return (luma(t1) - p(name + "_LumaMid")) * p(name + "_HeightContrast") + (p(name + "_HeightOffset") + 0.5) + jit

    layers = {}

    def out(name, color, rough, normal, h):
        attributes = make("MakeMaterialAttributes", {"BaseColor": maximum(color, 0.0), "Roughness": sat(rough), "Normal": normal})
        layers[name] = (attributes, sat(h))

    y0 = Y
    section("2  Bare soil and ash, read by more than one layer", LX, y0, G.LAYER_COLOR)
    soil1, soil = two_scale("mud_d", p("KU_Chernozem_Tile"), 2)
    soil_c = desat(soil, p("KU_Chernozem_Desat")) * p("KU_Chernozem_Tint")
    dusty_soil = soil_c * p("KU_ThinSoilGain")
    ash1, ash = two_scale("burnt_d", p("KU_Ash_Tile"), 5)
    MX = close_section()
    y0 += max(_section["rows"].values()) + 400

    def layer(name, title):
        nonlocal y0
        section(name + ": " + title, LX, y0, G.LAYER_COLOR)

    def end_layer():
        nonlocal y0, MX
        MX = max(MX, close_section())
        y0 += max(_section["rows"].values()) + 400

    layer("KU_DeadSteppe", "ash-blond thatch, a paler laid mat in the wind's swaths, dark soil where it thins; bleached on crowns, "
                           "rank in the valleys")
    g1, g = two_scale("thatch_d", p("KU_DeadSteppe_Tile"), 1)
    gain = (minimum(luma(g), p("KU_DeadSteppe_Clamp")) / p("KU_DeadSteppe_LumaMid") - 1.0) * p("KU_DeadSteppe_Contrast") + 1.0 \
        + (n_fine.pin("G") - 0.5) * 2.0 * p("KU_TuftColor")
    mat = sample("mat_d", x / p("KU_SteppeMat_Tile"), y / p("KU_SteppeMat_Tile")).pin("RGB")
    thatch = desat(minimum(g, p("KU_DeadSteppe_Clamp")), p("KU_DeadSteppe_Desat")) * p("KU_DeadSteppe_Tint")
    laid = sstep(0.42, 0.66, comb.pin("R")) * combed
    c = lerp(thatch, desat(mat, p("KU_DeadSteppe_Desat")) * p("KU_SteppeMat_Tint"), laid * p("KU_SteppeMat_Amount"))
    c = c * maximum(gain + comb_v * p("KU_CombColor"), 0.2)
    c = c * lerp(1.0, p("KU_HighTint"), sat(high + maximum(windward, 0.0) * 0.35))
    c = c * lerp(1.0, p("KU_LowTint"), low)
    thin = steep * p("KU_ThinSlope") + ((n_mid.pin("R") + comb.pin("R")) * 0.5 - 0.5) * p("KU_ThinNoise") \
        - (luma(g1) - p("KU_DeadSteppe_LumaMid")) * p("KU_ThinTexture") - windward * 0.08 + p("KU_ThinBias")
    open_soil = sstep(0.3, 1.15, thin) * p("KU_ThinMax")
    r = lerp(lerp(p("KU_DeadSteppe_Rough"), p("KU_SteppeLaid_Rough"), laid), p("KU_Chernozem_Rough"), open_soil)
    lean = comb_v * p("KU_CombNormal") * 0.5
    nn = tangent("thatch_n", x / p("KU_DeadSteppe_Tile"), y / p("KU_DeadSteppe_Tile"), p("KU_DeadSteppe_Normal")) \
        + append(append(-(lean * sa), lean * ca), make("Constant", {}, r=0.0))
    out("KU_DeadSteppe", lerp(c, dusty_soil, open_soil) * stain, r, nn, height("KU_DeadSteppe", g1, jitter + push(wind_thread, 0.25) - push(brush.pin("R"), 0.45)))
    end_layer()

    layer("KU_Chernozem", "black torn earth, clod tops drier")
    dry = sat((luma(soil) - p("KU_Chernozem_LumaMid")) * p("KU_Chernozem_DryGain"))
    out("KU_Chernozem", lerp(soil_c, soil_c * p("KU_Chernozem_DryTint"), dry), p("KU_Chernozem_Rough"),
        tangent("mud_n", x / p("KU_Chernozem_Tile"), y / p("KU_Chernozem_Tile"), p("KU_Chernozem_Normal")),
        height("KU_Chernozem", soil1, push(brush.pin("R")) - jitter))
    end_layer()

    layer("KU_Stubble", "drill rows along the nearest field's yaw, burnt in tongues along the rows")
    row = G.custom(STUBBLE_YAW_HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT2, "StubbleRowDirection", ["XY", "F0", "F1", "F2"],
                   _section["x"] + 230, _section["y"] - 60)
    _section["rows"][1] = 260
    for pin, e in (("XY", append(x, y)), ("F0", p("KU_StubbleField0")), ("F1", p("KU_StubbleField1")), ("F2", p("KU_StubbleField2"))):
        G.C(e.node, e.out, row, pin)
    cb, sb = pick(E(row, "", 1), "R"), pick(E(row, "", 1), "G")
    ru, rv = x * cb + y * sb, y * cb - x * sb
    su, sv = ru / p("KU_Stubble_Tile"), rv / p("KU_Stubble_Tile")
    s1 = sample("stubble_d", su, sv)
    tongue = sample("noise", ru / p("KU_BurnLength"), rv / p("KU_BurnWidth"))
    burnt = sstep(p("KU_BurnMin"), p("KU_BurnMax"), tongue.pin("R") * 0.6 + n_mid.pin("G") * 0.4
                  + (0.5 - luma(s1.pin("RGB")) * 2.0) * 0.12 + (n_fine.pin("G") - 0.5) * 0.18)
    char = desat(ash, p("KU_Ash_Desat")) * p("KU_Char_Tint")
    straw = desat(s1.pin("RGB"), p("KU_Stubble_Desat")) * p("KU_Stubble_Tint") * ((n_large.pin("G") - 0.5) * 0.3 + 1.0)
    c = lerp(straw, char + straw * p("KU_BurnRowShow"), burnt * p("KU_BurnAmount"))
    ns = tangent("stubble_n", su, sv, p("KU_Stubble_Normal"))
    nu, nw = pick(ns, "R"), pick(ns, "G")
    nn = append(append(nu * cb - nw * sb, nu * sb + nw * cb), pick(ns, "B"))
    row_thread = sample("brush", ru / p("KU_BrushTile"), rv / p("KU_BrushTile")).pin("G")
    out("KU_Stubble", c * stain, lerp(s1.pin("A") * p("KU_Stubble_Rough"), p("KU_Ash_Rough"), burnt), nn,
        height("KU_Stubble", s1.pin("RGB"), push(row_thread, 1.3) - jitter * 0.6))
    end_layer()

    layer("KU_Chalk", "pale chalk rubble with dark soil in its seams; a thin paint shows on steep ground first")
    k1, k = two_scale("chalk_d", p("KU_Chalk_Tile"), 4)
    kc = clamp((desat(k, p("KU_Chalk_Desat")) - p("KU_Chalk_BlackPoint")) * p("KU_Chalk_Contrast"), 0.02, 1) * p("KU_Chalk_Tint")
    seam = sstep(p("KU_Chalk_SoilMin"), p("KU_Chalk_SoilMax"), n_fine.pin("G") * 0.55 + n_mid.pin("G") * 0.45
                 - (luma(k1) - p("KU_Chalk_LumaMid")) * 0.5) * p("KU_Chalk_SoilShow")
    chalk_h = height("KU_Chalk", k1, push(brush.pin("A")) - jitter * p("KU_Chalk_EdgeNoise"))
    out("KU_Chalk", lerp(kc, dusty_soil, seam), p("KU_Chalk_Rough"),
        tangent("chalk_n", x / p("KU_Chalk_Tile"), y / p("KU_Chalk_Tile"), p("KU_Chalk_Normal")),
        sat(chalk_h) + (steep - 0.5) * p("KU_Chalk_SlopeBleed"))
    end_layer()

    layer("KU_WetMud", "the soil texture at its own size; its hollows lie wet, darker and smoother")
    m1, m = two_scale("mud_d", p("KU_WetMud_Tile"), 3)
    wet = one_minus(sstep(p("KU_WetMud_PoolMin"), p("KU_WetMud_PoolMax"), luma(m1) + (n_fine.pin("R") - 0.5) * 0.10))
    mc = desat(m, p("KU_WetMud_Desat")) * p("KU_WetMud_Tint") * lerp(1.0, p("KU_WetMud_Darken"), wet)
    nm = tangent("mud_n", x / p("KU_WetMud_Tile"), y / p("KU_WetMud_Tile"), p("KU_WetMud_Normal") * one_minus(wet * 0.7))
    out("KU_WetMud", mc, lerp(p("KU_WetMud_Rough"), p("KU_WetMud_PoolRough"), wet), nm, height("KU_WetMud", m1, push(brush.pin("R")) - jitter))
    end_layer()

    layer("KU_Ash", "scorched ground, a little blown ash, a faint radixite stain")
    ac = desat(ash, p("KU_Ash_Desat")) * p("KU_Ash_Tint")
    ac = lerp(ac, p("KU_Ash_PaleColor"), sstep(0.5, 0.8, n_fine.pin("G")) * p("KU_Ash_PaleAmount"))
    ac = lerp(ac, luma(ac) * p("KU_Ash_RadixiteTint"), sstep(0.45, 0.7, n_mid.pin("R")) * p("KU_Ash_Radixite"))
    out("KU_Ash", ac, p("KU_Ash_Rough"), tangent("burnt_n", x / p("KU_Ash_Tile"), y / p("KU_Ash_Tile"), p("KU_Ash_Normal")),
        height("KU_Ash", ash1, push(brush.pin("B")) - jitter))
    end_layer()

    # 3 -- blend
    BY = Y + 2000
    section("3  Height blend of the six weight-blended layers", MX, BY, G.INPUT_COLOR)
    inputs = []
    for i, name in enumerate(LAYERS):
        entry = unreal.LayerBlendInput()
        entry.set_editor_property("layer_name", name)
        entry.set_editor_property("blend_type", unreal.LandscapeLayerBlendType.LB_HEIGHT_BLEND)
        entry.set_editor_property("preview_weight", 1.0 if i == 0 else 0.2)     # 0 would compile the layer out off a landscape
        inputs.append(entry)
    blend = node("LandscapeLayerBlend", 0, layers=inputs)
    for name in LAYERS:
        attributes, h = layers[name]
        G.C(attributes.node, "", blend, "Layer " + name)
        G.C(h.node, "", blend, "Height " + name)
    BX = close_section()

    # 4 -- blight and macro colour
    def call(name, inputs, column):
        n = G.function_call(shared_function(name), _section["x"] + column * 230, _section["y"] + _section["rows"].get(column, 0))
        _section["rows"][column] = _section["rows"].get(column, 0) + 320
        for pin, e in inputs.items():
            G.C(e.node, e.out, n, pin)
        return E(n, "", column)

    def switch(name, on, off):
        return make("StaticSwitchParameter", {"True": on, "False": off}, parameter_name=name, default_value=False, group="KU Switches")

    section("4  Radixite blight (shared function), then the colour change over about 110 m: brightness, hue, windward slopes. "
            "The RVT reads the ground here; the trenches' banks take their colour from it.", BX, BY)
    ground = E(blend, "", 0)
    blight = call("RadixiteBlight", {"Attributes": ground, "DirtColor": p("KU_FurrowSoil")}, 1)
    parts = make("BreakMaterialAttributes", {"Attr": switch("LS_RadixiteBlight", blight.pin("Attributes"), ground)})
    tone = (n_large.pin("R") - 0.5) * 2.0 * p("KU_MacroValue") + 1.0 + high * 0.04 + windward * p("KU_AspectValue")
    hue = sat((n_large.pin("G") - 0.5) * 2.2 + 0.5 + windward * 0.25)
    base = sat(parts.pin("BaseColor") * tone * lerp(p("KU_MacroCool"), p("KU_MacroWarm"), hue))
    rough = clamp(parts.pin("Roughness"), 0.05, 1)
    normal = make("Normalize", {"": parts.pin("Normal")})
    ground = make("MakeMaterialAttributes", {"BaseColor": base, "Roughness": rough, "Normal": normal, "Specular": p("KU_Specular"),
                                             "Metallic": parts.pin("Metallic"), "AmbientOcclusion": parts.pin("AmbientOcclusion")})
    TS = unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_TANGENT
    to_world = make("Transform", {"": normal}, transform_source_type=TS, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    world_z = pick(E(node("WorldPosition", 0), "", 0), "B")
    make("RuntimeVirtualTextureOutput", {"BaseColor": base, "Specular": p("KU_Specular"), "Roughness": rough, "Normal": to_world,
                                         "WorldHeight": world_z})
    DX = close_section()

    # 5 -- main pass only
    section("5  Main pass only, all shared functions: tank ruts, old plough furrows (Field<i>_* from write_fields()), mud in the "
            "ruts of wet ground", DX, BY)
    weight = {name: E(node("LandscapeLayerSample", 0, parameter_name=name, preview_weight=0.0), "", 0) for name in LAYERS}
    soft = None
    for name in LAYERS:
        term = weight[name] * SOFTNESS[name]
        soft = term if soft is None else soft + term
    ground = E(ground.node, "", 0)
    trails = call("TankTrails", {"Attributes": ground, "SoftGround": sat(soft)}, 8)
    trailed = switch("LS_TankTrails", trails.pin("Attributes"), ground)
    furrows = call("FieldFurrows", {"Attributes": trailed, "SoilColor": p("KU_FurrowSoil")}, 10)
    ruts = call("WetRuts", {"Attributes": furrows.pin("Attributes"), "RutCentre": trails.pin("RutCentre"), "Damp": weight["KU_WetMud"],
                            "GrassWeight": sat(weight["KU_WetMud"] * 2.0), "SoilColor": p("KU_FurrowSoil"),
                            "DetailNoise": furrows.pin("DetailNoise")}, 11)
    final = make("BreakMaterialAttributes", {"Attr": switch("LS_GroundDetail", ruts.pin("Attributes"), trailed)})
    MP = unreal.MaterialProperty
    for pin, prop in (("BaseColor", MP.MP_BASE_COLOR), ("Metallic", MP.MP_METALLIC), ("Specular", MP.MP_SPECULAR),
                      ("Roughness", MP.MP_ROUGHNESS), ("Normal", MP.MP_NORMAL), ("EmissiveColor", MP.MP_EMISSIVE_COLOR),
                      ("AmbientOcclusion", MP.MP_AMBIENT_OCCLUSION)):
        if not G.mel.connect_material_property(final.node, pin, prop):
            G.failures.append("root pin " + pin)
    grass_y = BY + max(_section["rows"].values()) + 500
    OX = close_section()

    section("6  Landscape grass (LS_GroundGrass, off): dry tufts on the steppe, none in ploughed fields, water or blight", DX, grass_y)
    zero = make("Constant", {}, r=0.0)
    steppe = make("LandscapeLayerSample", {}, parameter_name="KU_DeadSteppe", preview_weight=0.0)
    tufts = call("GrassWeights", {"Grassiness": zero, "SandWeight": steppe, "FieldMask": furrows.pin("FieldMask"),
                                  "BlightMask": switch("LS_RadixiteBlight", blight.pin("Blight"), zero)}, 3)
    grass_input = unreal.GrassInput()
    grass_input.set_editor_property("name", "LGT_Trains_Dry")
    grass_input.set_editor_property("grass_type", load(GRASS_TYPE))
    gated = switch("LS_GroundGrass", tufts.pin("Dry"), zero)
    grass = node("LandscapeGrassOutput", gated.column + 1, grass_types=[grass_input])
    G.C(gated.node, "", grass, "LGT_Trains_Dry")
    close_section()
    library = getattr(unreal, "RTSMaterialGraphLibrary", None)
    if library:
        library.set_material_output_position(material, OX, BY)


# ---- assets

def load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError("missing asset " + path)
    return asset


def shared_function(name):
    """Loaded and called, never rebuilt: a rebuild gives the pins new ids and unhooks every other landscape."""
    return load(FUNCTIONS + name)


def exists(path):
    return unreal.EditorAssetLibrary.does_asset_exist(path)


def create(name, folder, cls, factory):
    unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, cls, factory)
    return load(folder + "/" + name)


def save(asset):
    """Saves and checks that the file landed: saves have silently missed the disk in this project."""
    path = asset.get_path_name().split(".")[0]
    disk = G.CONTENT_DIR + path[len("/Game/"):] + ".uasset"
    before = os.path.getmtime(disk) if os.path.exists(disk) else 0.0
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, False):
        G.failures.append("save failed: " + path)
    elif not os.path.exists(disk) or os.path.getmtime(disk) <= before:
        G.failures.append("not on disk: " + disk)


def import_textures(force=False):
    """T_KU_Stubble_D / _N from the PNGs of ku_landscape_preview.py; an imported one is kept unless force."""
    done, tools = [], unreal.AssetToolsHelpers.get_asset_tools()
    for key in ("stubble_d", "stubble_n", "brush"):
        path = TEXTURES[key][0]
        folder, name = path.rsplit("/", 1)
        if exists(path) and not force:
            continue
        source = "%s/%s.png" % (TEX_SOURCE, name)
        if not os.path.exists(source):
            raise RuntimeError("missing %s: run ku_landscape_preview.py textures" % source)
        task = unreal.AssetImportTask()
        task.filename, task.destination_path, task.destination_name = source, folder, name
        task.automated, task.replace_existing, task.save = True, True, False
        tools.import_asset_tasks([task])
        tex, normal, colour = load(path), key.endswith("_n"), TEXTURES[key][1]
        T = unreal.TextureCompressionSettings
        tex.set_editor_property("compression_settings", T.TC_NORMALMAP if normal else T.TC_DEFAULT if colour else T.TC_MASKS)
        tex.set_editor_property("srgb", colour)
        tex.set_editor_property("flip_green_channel", False)
        tex.set_editor_property("virtual_texture_streaming", False)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if normal else unreal.TextureGroup.TEXTUREGROUP_WORLD)
        save(tex)
        done.append(name)
    return done


def load_textures():
    _textures.clear()
    for key, (path, srgb) in TEXTURES.items():
        tex = load(path)
        if bool(tex.get_editor_property("srgb")) != srgb:
            G.failures.append("%s: sRGB is not %s" % (path, srgb))
        if tex.get_editor_property("virtual_texture_streaming"):
            G.failures.append("virtual texture: " + path)
        _textures[key] = tex


def material_asset():
    """The master, created on first use; a rebuild deletes its nodes one by one and keeps the asset, so the instance
    keeps its parent and overrides."""
    material = load(MAT_PATH) if exists(MAT_PATH) else create(MAT_NAME, KU_DIR, unreal.Material, unreal.MaterialFactoryNew())
    for _ in range(4):
        for e in G.live_expressions(material):
            G.mel.delete_material_expression(material, e)
    left = G.live_expressions(material)
    if left:
        raise RuntimeError("%d expressions survived the clear of %s" % (len(left), MAT_PATH))
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_SURFACE)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    material.set_editor_property("tangent_space_normal", True)
    material.set_editor_property("use_material_attributes", False)
    material.set_editor_property("used_with_nanite", True)
    return material


def instance_asset(material):
    """MI_LS_Kursk. Shared-function values are written once, when it is created: later tuning on it survives a rerun."""
    created = not exists(MI_PATH)
    mi = create(MI_NAME, KU_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()) if created else load(MI_PATH)
    if mi.get_editor_property("parent") != material:
        mi.set_editor_property("parent", material)
    # The setters return False on a fresh instance even when they work, so the values are read back instead.
    for name in SWITCHES_ON:
        G.mel.set_material_instance_static_switch_parameter_value(mi, name, True)
    if created:
        for name, value in MI_SCALARS.items():
            G.mel.set_material_instance_scalar_parameter_value(mi, name, value)
    G.mel.update_material_instance(mi)
    for name in SWITCHES_ON:
        if not G.mel.get_material_instance_static_switch_parameter_value(mi, name):
            G.failures.append("MI switch %s is off" % name)
    for name, value in MI_SCALARS.items():
        got = G.mel.get_material_instance_scalar_parameter_value(mi, name)
        if created and abs(got - value) > 1e-4:
            G.failures.append("MI %s is %s, wanted %s" % (name, got, value))
    return mi, created


def layer_infos():
    """<Layer>_LayerInfo in DATA. LayerName is read-only to Python; the console SET command fills it (headless editors only)."""
    for name in LAYERS:
        path = "%s/%s_LayerInfo" % (DATA_DIR, name)
        info = load(path) if exists(path) else create(name + "_LayerInfo", DATA_DIR, unreal.LandscapeLayerInfoObject, None)
        if str(info.get_editor_property("layer_name")) == name and os.path.exists(G.CONTENT_DIR + path[len("/Game/"):] + ".uasset"):
            continue
        unreal.SystemLibrary.execute_console_command(None, "set %s LayerName %s" % (info.get_path_name(), name))
        info.set_editor_property("no_weight_blend", False)
        info.set_editor_property("layer_usage_debug_color", unreal.LinearColor(*DEBUG_COLORS[name], 1.0))
        got = str(info.get_editor_property("layer_name"))
        if got == name:
            save(info)
        else:       # never leave a misnamed info on disk: importing a landscape with it crashes
            G.failures.append("layer info %s has layer name %s (not saved)" % (path, got))


# ---- old ploughland and grass: called by the coordinator once the map's fields are known

def field_values(corners, yaw, spacing, first_row=0.0):
    """Field<i>_A..E of one ploughed field, in the format of ls_detail_build.py. corners: four (x, y) in metres; yaw of
    the furrows in degrees; spacing in metres, ridge to ridge."""
    pts = [(cx * 100.0, cy * 100.0) for cx, cy in corners]
    if len(pts) != 4:
        raise ValueError("a field needs four corners")
    if sum(pts[k][0] * pts[(k + 1) % 4][1] - pts[(k + 1) % 4][0] * pts[k][1] for k in range(4)) < 0:
        pts.reverse()
    normals, offsets = [], []
    for k in range(4):
        (x0, y0), (x1, y1) = pts[k], pts[(k + 1) % 4]
        length = max(math.hypot(x1 - x0, y1 - y0), 0.001)
        nx, ny = -(y1 - y0) / length, (x1 - x0) / length
        normals.append((nx, ny))
        offsets.append(nx * x0 + ny * y0)
    a = math.radians(yaw)
    centre = [sum(q[i] for q in pts) / 4 for i in (0, 1)]
    return pts, [(centre[0], centre[1], math.cos(a), math.sin(a)), (2 * math.pi / (spacing * 100.0), first_row * 100.0, 0.0, 0.0),
                 normals[0] + normals[1], normals[2] + normals[3], tuple(offsets)]


def write_fields(fields):
    """Ploughed fields of MI_LS_Kursk: [(four corners in m, furrow yaw, spacing in m or None)], at most 10. [] clears them."""
    if len(fields) > MAX_FIELDS:
        raise ValueError("at most %d fields" % MAX_FIELDS)
    mi, corners = load(MI_PATH), []
    set_vector = lambda name, v: G.mel.set_material_instance_vector_parameter_value(mi, name, unreal.LinearColor(*v))
    for i in range(MAX_FIELDS):
        values = [(0.0,) * 4] * 5
        if i < len(fields):
            pts, values = field_values(fields[i][0], fields[i][1], fields[i][2] or FURROW_SPACING_M)
            corners += pts
        for suffix, v in zip("ABCDE", values):
            set_vector("Field%d_%s" % (i, suffix), v)
    m = FIELD_MARGIN_CM
    xs, ys = [q[0] for q in corners], [q[1] for q in corners]
    set_vector("FieldBounds", (min(xs) - m, min(ys) - m, max(xs) + m, max(ys) + m) if corners else (0.0,) * 4)
    G.mel.set_material_instance_scalar_parameter_value(mi, "FieldCount", float(len(fields)))
    G.mel.update_material_instance(mi)
    save(mi)
    got = G.mel.get_material_instance_scalar_parameter_value(mi, "FieldCount")
    print("RESULT ku_landscape_fields %s" % ("OK %d" % got if got == len(fields) and not G.failures else "FAIL %s %s" % (got, G.failures)))


def enable_grass(on=True, min_height_cm=-40.0):
    """Dry tufts on the steppe. Then: Build > Build Grass Maps in an editor with a GPU, and save the map."""
    mi = load(MI_PATH)
    G.mel.set_material_instance_static_switch_parameter_value(mi, "LS_GroundGrass", on)
    G.mel.set_material_instance_scalar_parameter_value(mi, "Grass_MinHeight", min_height_cm)
    G.mel.update_material_instance(mi)
    save(mi)
    got = bool(G.mel.get_material_instance_static_switch_parameter_value(mi, "LS_GroundGrass"))
    print("RESULT ku_landscape_grass %s" % ("OK" if got == on and not G.failures else "FAIL %s %s" % (got, G.failures)))


# ---- checks

def texture_bindings(owner, seen=None):
    """(parameter, texture, sampler source) of every texture the graph and the functions it calls can bind, with all
    static switches on: the material's own shader resources, weight maps apart."""
    seen = set() if seen is None else seen
    found = set()
    if owner.get_path_name() in seen:
        return found
    seen.add(owner.get_path_name())
    for e in G.live_expressions(owner):
        if isinstance(e, unreal.MaterialExpressionMaterialFunctionCall):
            function = e.get_editor_property("material_function")
            if function:
                found |= texture_bindings(function, seen)
        elif isinstance(e, unreal.MaterialExpressionTextureBase):
            tex = e.get_editor_property("texture")
            sampled = isinstance(e, unreal.MaterialExpressionTextureSample)
            parameter = str(e.get_editor_property("parameter_name")) if isinstance(e, unreal.MaterialExpressionTextureSampleParameter) else ""
            found.add((parameter, tex.get_path_name() if tex else "none", str(e.get_editor_property("sampler_source")) if sampled else "from asset"))
    return found


def log_sizes():
    folder = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_log_dir())
    return {os.path.join(folder, f): os.path.getsize(os.path.join(folder, f)) for f in os.listdir(folder) if f.endswith(".log")}


def compile_errors(before):
    """Log lines written since `before` that report a failed compile of this material."""
    bad, follow = [], 0
    for path, size in log_sizes().items():
        if size <= before.get(path, 0):
            continue
        with open(path, "rb") as f:
            f.seek(before.get(path, 0))
            for line in f.read().decode("utf-8", "replace").splitlines():
                if "Failed to compile" in line and "LS_Kursk" in line:
                    bad.append(line.strip()[:300])
                    follow = 6          # the errors themselves follow it
                elif follow:
                    follow -= 1
                    if "rror" in line:
                        bad.append(line.strip()[:300])
    return bad


def check(material, mi, before):
    report, measured = {}, True
    for label, asset in (("master", material), ("instance", mi)):
        st = G.mel.get_statistics(asset)
        numbers = (st.num_pixel_shader_instructions, st.num_samplers, st.num_pixel_texture_samples)
        measured &= numbers[0] > 0
        report[label] = "pixel instructions %d, samplers %d, texture samples %d" % numbers if numbers[0] > 0 else "unmeasured (no shader statistics, as under -nullrhi)"
    errors = compile_errors(before)
    G.failures.extend(errors)
    report["compile errors in the log"] = len(errors)
    bindings = texture_bindings(material)
    weight_maps = -(-len(LAYERS) // 4)
    total = len(bindings) + weight_maps + ENGINE_SRVS
    from_asset = sum(1 for b in bindings if b[2] == "from asset")
    report["SRVs"] = "%d textures + %d weight maps = %d of about %d for the material; %d of %d with the engine's ~%d" % (
        len(bindings), weight_maps, len(bindings) + weight_maps, SRV_TARGET, total, SRV_LIMIT, ENGINE_SRVS)
    report["own sampler slots"] = "%d (the rest use the shared wrap sampler)" % from_asset
    if len(bindings) + weight_maps > SRV_TARGET:
        G.failures.append("too many textures: %d" % len(bindings))
    if not bindings:
        G.failures.append("no texture found in the graph")
    for b in sorted(bindings):
        print("  texture", b)
    if mi.get_editor_property("parent") != material:
        G.failures.append("the instance has another parent")
    for name in LAYERS:
        path = "%s/%s_LayerInfo" % (DATA_DIR, name)
        if not exists(path) or str(load(path).get_editor_property("layer_name")) != name:
            G.failures.append("layer info missing or misnamed: " + path)
    painted = {str(e.get_editor_property("parameter_name")) for e in G.live_expressions(material) if isinstance(e, unreal.MaterialExpressionLandscapeLayerSample)}
    if painted != set(LAYERS):
        G.failures.append("layer samples: %s" % sorted(painted))
    outputs = [cls for cls in ("RuntimeVirtualTextureOutput", "LandscapeGrassOutput", "LandscapeLayerBlend")
               if not any(isinstance(e, getattr(unreal, "MaterialExpression" + cls)) for e in G.live_expressions(material))]
    if outputs:
        G.failures.append("missing nodes: %s" % outputs)
    report["expressions"] = len(G.live_expressions(material))
    return report, measured


def run():
    global G
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Docs/Landscape")
    import ls_graph
    G = importlib.reload(ls_graph)
    del G.failures[:]
    before = log_sizes()
    print("textures imported:", import_textures())
    load_textures()
    layer_infos()
    material = material_asset()
    build(material)
    G.mel.recompile_material(material)
    mi, created = instance_asset(material)
    print("instance created:", created)
    report, measured = check(material, mi, before)
    for name, value in report.items():
        print("%s: %s" % (name, value))
    save(material)
    save(mi)
    for failure in G.failures:
        print("  failure:", failure)
    return not G.failures, measured


if unreal is not None:
    try:
        passed, measured = run()
        if not measured:
            print("NOTE shader compile NOT verified: this editor gives no shader statistics")
        print("RESULT ku_landscape_build OK" if passed else "RESULT ku_landscape_build FAIL %d failures, first: %s" % (len(G.failures), G.failures[0]))
    except Exception as error:
        traceback.print_exc(file=sys.stdout)
        print("RESULT ku_landscape_build FAIL %s: %s" % (type(error).__name__, error))

"""Shared by check_glass.py and preview_glass.py: build_wet_look.py without Unreal (its WET and BODY code), and one HLSL function per Custom node."""
import importlib.util, os, sys, types
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/glass_test/materials/"
sys.path.insert(0, HERE)
import glass_shaders as G


def wet_look():
    class Any:
        def __getattr__(self, n): return Any()
        def __call__(self, *a, **k): return Any()
    u = types.ModuleType("unreal")
    for n in ("EditorAssetLibrary", "MaterialEditingLibrary", "AssetToolsHelpers", "MaterialProperty", "MaterialSamplerType", "FunctionInputType", "CustomMaterialOutputType"):
        setattr(u, n, Any())
    sys.modules["unreal"] = u
    spec = importlib.util.spec_from_file_location("wet", os.path.join(os.path.dirname(HERE), "build_wet_look.py"))
    m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
    return m


B = wet_look()
f = lambda names, n=1: [(x, n, None) for x in names.split()]
BODY_IN = f("Masks", 4) + f("Uv", 2) + f("NormalMap GlowColor HornDark HornPale", 3) + f("Wither Beat Time FilmTiling Relief HornRough BoneFromAlpha BeatGlow") + [("Flow", "T", 0), ("Film", "T", 0)] + f("RoughDull RoughWet SpecAlive SpecWet Lift ShadeLift GlowStrength")
NODES = {"Body": (B.BODY, BODY_IN, [("Normal", 3), ("Glow", 3), ("Rough", 1), ("Spec", 1), ("Ao", 1)]),
         "RestFrame": (G.REST_FRAME, G.REST_FRAME_IN, G.REST_FRAME_OUT),
         "Specimen": (B.WET + G.SPECIMEN, G.SPECIMEN_IN, G.SPECIMEN_OUT),
         "Volcanic": (B.WET + G.VOLCANIC + "return Oil;", G.VOLCANIC_IN, G.VOLCANIC_OUT),
         "VolcanicEnd": (B.WET + G.VOLCANIC_END, G.VOLCANIC_END_IN, G.VOLCANIC_END_OUT),
         "Bomb": (B.WET + G.BOMB, G.BOMB_IN, G.BOMB_OUT),
         "BombEnd": (B.WET + G.BOMB_END, G.BOMB_END_IN, G.BOMB_END_OUT)}
KIND = {1: "float", 2: "float2", 3: "float3", 4: "float4"}
PARAM = "struct FView { float MaterialTextureDerivativeMultiply; float4 AtmosphereLightDirection[1]; }; struct FParam { float3 CameraVector; float3x3 TangentToWorld; float3 WorldPosition_CamRelative; }; static FView View;\n"


def function(name):
    code, ins, outs = NODES[name]
    args = []
    for n, k, _ in ins:
        args += ["Texture2D %s, SamplerState %sSampler" % (n, n)] if k == "T" else ["%s %s" % (KIND[k], n)]
    args += ["inout %s %s" % (KIND[k], n) for n, k in outs] + ["FParam Parameters"]
    return "float3 Fn%s(%s)\n{\n%s\n}\n" % (name, ", ".join(args), code)

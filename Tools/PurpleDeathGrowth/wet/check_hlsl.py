"""Compiles the shader code of build_wet_look.py with dxc, without Unreal: finds typing errors in seconds."""
import re, subprocess, sys, types, os
sys.modules["unreal"] = u = types.ModuleType("unreal")
class Any:
    def __getattr__(self, n): return Any()
    def __call__(self, *a, **k): return Any()
for n in ("EditorAssetLibrary", "MaterialEditingLibrary", "AssetToolsHelpers", "MaterialProperty", "MaterialSamplerType", "FunctionInputType"):
    setattr(u, n, Any())
class CT: CMOT_FLOAT1, CMOT_FLOAT2, CMOT_FLOAT3, CMOT_FLOAT4 = 1, 2, 3, 4
u.CustomMaterialOutputType = CT
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import importlib.util
# check_hlsl.py <another build script>: its numbers, for a comparison
spec = importlib.util.spec_from_file_location("B", sys.argv[1] if len(sys.argv) > 1 else os.path.join(sys.path[0], "build_wet_look.py")); B = importlib.util.module_from_spec(spec); spec.loader.exec_module(B)
DXC = "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/ThirdParty/ShaderConductor/Win64/dxc.exe"
TMP = "D:/UE5Projects/RTS_Survival/Saved/Paris/death2/look/hlsl/"
os.makedirs(TMP, exist_ok=True)
F = lambda s: [("float", n) for n in s.split()]
F3 = lambda s: [("float3", n) for n in s.split()]
T = lambda s: [x for n in s.split() for x in (("Texture2D", n), ("SamplerState", n + "Sampler"))]
LOOK = F("RoughDull RoughWet SpecAlive SpecWet Lift ShadeLift GlowStrength")
FIELD = T("Field") + [("float4", "Grid")] + F("Time")
src = open(B.__file__).read()
tail = re.search(r'coat_node\(g, """(.*?)"""', src, re.S).group(1)
grows = re.search(r'custom\(FIELD \+ """(.*?)"""', src, re.S).group(1)
CIN = F3("P N0") + F("Below Amount Dry Time") + T("Flow Trunks Film") + F("Scale Relief Stone Stretch Dark VeinGlow" + (" Size" if "step(150.0, Size)" in B.COAT else "") + (" Local" if "Local > 0" in B.COAT else ""))
COUT = F3("NewNormal Glow") + F("Rough Spec Ao Cover Wash")
JOBS = {
    "surface": ("vs", B.SURFACE, "float4", FIELD + T("Fold") + F3("Pos") + F("FoldCm LipCm HangCm"), F3("Extra0 Lift")),
    "skin": ("ps", B.SKIN, "float3", FIELD + T("Flow Trunks Fold Film") + F3("Pos") + [("float4", "S"), ("float3", "Extra")] + F("FoldCm FoldRelief TrunkRelief FineRelief Slime ThinLight DeepGlow Tint Cut Test" + (" DuskTame DuskRough DuskSpec DuskShine" if "DuskTame" in B.SKIN else "") + (" DuskGlint" if "DuskGlint" in B.SKIN else "") + (" DuskRed" if "DuskRed" in B.SKIN else "")) + LOOK,
             F("Rough Spec Ao Metal") + F3("Glow Normal")),
    "body": ("ps", B.BODY, "float3", [("float4", "Masks"), ("float2", "Uv")] + F3("NormalMap GlowColor HornDark HornPale") + F("Wither Beat Time FilmTiling Relief HornRough BoneFromAlpha BeatGlow") + T("Flow Film") + LOOK,
             F("Rough Spec Ao") + F3("Glow Normal")),
    "wall": ("ps", B.COAT + tail, "float3", CIN + F3("Base") + F("BaseRough BaseAo") + LOOK, COUT + F("OutRough OutSpec OutAo") + F3("OutGlow")),
    "vehicle": ("ps", B.COAT + "return Colour;", "float3", CIN + LOOK, COUT),
    "rubblepaint": ("ps", B.COAT + "return Colour;", "float3", CIN + LOOK, COUT),
    "rubblemask": ("ps", getattr(B, "STONE_MASK", "return 0;"), "float", F3("P N0") + F("Below Amt Scale") + T("Flow"), F("Unused")),
    "rubble": ("vs", B.RUBBLE, "float3", FIELD + F("WorldTime Landed Seconds TopCm LiftCm") + F3("Pos Camera"), F3("State")),
    "detail": ("vs", B.FIELD + grows, "float3", FIELD + F("X Y Raise") + F3("Pivot Pos"), [("float2", "Info")]),
}
bad = 0
for name, (stage, code, kind, ins, outs) in JOBS.items():
    tex = [n for t, n in ins if t == "Texture2D"]; val = [(t, n) for t, n in ins if t.startswith("float")]
    h = "cbuffer E { float4 cSun; float4 cCam; float3x3 cTurn; };\nstruct V { float MaterialTextureDerivativeMultiply; float4 AtmosphereLightDirection[1]; }; static const V View = {1.0, {cSun}};\n"
    h += "struct M { float3 CameraVector; float3x3 TangentToWorld; }; static const M Parameters = {cCam.xyz, cTurn}; float3 TransformLocalVectorToWorld(M m, float3 v) { return mul(v, m.TangentToWorld); }\n"
    h += "".join("Texture2D g%s; SamplerState g%sSampler;\n" % (n, n) for n in tex)
    h += "cbuffer C {%s};\n" % " ".join("%s c%s;" % v for v in val)
    h += "%s Fn(%s)\n{\n%s\n}\n" % (kind, ", ".join(["%s %s" % i for i in ins] + ["inout %s %s" % o for o in outs]), code)
    moving = {"Pos", "Uv", "P", "S", "N0"}
    # numbers that are constants in the graph, so that the compiler drops what a material does not use
    fixed = {"wall": dict(Local=0, Stone=0, Stretch=2.6), "vehicle": dict(Local=1, Stone=0, Stretch=1, VeinGlow=0), "rubblepaint": dict(Local=0, Stone=1, Stretch=1, VeinGlow=0)}.get(name, {}) if hasattr(B, "STONE_MASK") else {"wall": dict(Stretch=2.6), "vehicle": dict(Stretch=1, VeinGlow=0), "rubblepaint": dict(Stretch=1, VeinGlow=0)}.get(name, {})
    args = ", ".join(["g" + n if not t.startswith("float") else ("c%s + p.xyzw%s" % (n, {"float": ".x", "float2": ".xy", "float3": ".xyz", "float4": ""}[t]) if n in moving else "%.1f" % fixed[n] if n in fixed else "c" + n) for t, n in ins] + ["o_" + n for _, n in outs])
    total = " + ".join(["dot(o_%s, 1)" % n if t != "float" else "o_" + n for t, n in outs])
    h += "float4 main(float4 p : P0) : %s {\n%s\nreturn dot(Fn(%s), 1) + %s; }\n" % ("SV_Target" if stage == "ps" else "SV_Position", "".join("%s o_%s = 0;" % o for o in outs), args, total)
    open(TMP + name + ".hlsl", "w").write(h)
    r = subprocess.run([DXC, "-T", stage + "_6_0", "-E", "main", "-HV", "2021", TMP + name + ".hlsl", "-Fc", TMP + name + ".txt"], capture_output=True, text=True)
    asm = open(TMP + name + ".txt").read() if r.returncode == 0 else ""
    print(name, "ok" if r.returncode == 0 else "FAILED", "instructions", len(re.findall(r"^\s+(%\d+ = |call|br )", asm, re.M)), "reads", len(re.findall(r"call .*dx\.op\.(sample|textureLoad)", asm)))
    if r.returncode or "warning" in r.stderr:
        print(r.stderr[:2500])
    bad += r.returncode != 0
sys.exit(bad)

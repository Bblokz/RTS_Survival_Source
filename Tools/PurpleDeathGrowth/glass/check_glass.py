"""Compiles the glass shader code with dxc, without Unreal: typing errors in seconds, instructions and texture reads beside the wet skin (Body = MF_PD_Skin)."""
import os, re, subprocess
from glass_common import *
DXC = "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/ThirdParty/ShaderConductor/Win64/dxc.exe"
TMP = OUT + "hlsl/"; os.makedirs(TMP, exist_ok=True)
bad, table = 0, {}
for name, (code, ins, outs) in NODES.items():
    h = PARAM + "cbuffer E { float4 cSun; float4 cCam; float3x3 cTurn; };\n" + "".join("Texture2D g%s; SamplerState g%sSampler;\n" % (n, n) for n, k, _ in ins if k == "T")
    h += "cbuffer C { %s };\n" % " ".join("%s c%s;" % (KIND[k], n) for n, k, _ in ins if k != "T") + function(name)
    moving = {"Rest", "Local", "ToCam", "LocalN", "WorldN", "World", "Uv", "TurnedN", "BentT"}
    args = []
    for n, k, _ in ins:
        args.append("g%s, g%sSampler" % (n, n) if k == "T" else "c%s%s" % (n, " + p.%s" % "xyzw"[:k] if n in moving else ""))
    outs_ = "".join("%s o%s = 0;\n" % (KIND[k], n) for n, k in outs)
    h += "float4 main(float4 p : P0) : SV_Target {\nFParam Pa; Pa.CameraVector = cCam.xyz; Pa.TangentToWorld = cTurn; Pa.WorldPosition_CamRelative = p.yzx * cCam.xyz; View.MaterialTextureDerivativeMultiply = 1; View.AtmosphereLightDirection[0] = cSun;\n" + outs_
    h += "float3 c = Fn%s(%s, Pa);\nreturn dot(c, 1) + %s; }\n" % (name, ", ".join(args + ["o" + n for n, _ in outs]), " + ".join("dot(o%s, 1)" % n if k > 1 else "o" + n for n, k in outs))
    open(TMP + name + ".hlsl", "w").write(h)
    if os.path.exists(TMP + name + ".txt"): os.remove(TMP + name + ".txt")
    r = subprocess.run([DXC, "-T", "ps_6_0", "-E", "main", "-HV", "2021", TMP + name + ".hlsl", "-Fc", TMP + name + ".txt"], capture_output=True, text=True)
    asm = open(TMP + name + ".txt").read() if r.returncode == 0 else ""
    table[name] = len(re.findall(r"^\s+(%\d+ = |call|br )", asm, re.M)), len(re.findall(r"call .*dx\.op\.(?:sample|textureLoad)", asm))
    print("%-12s %s instructions %d reads %d" % (name, "ok" if r.returncode == 0 else "FAILED", *table[name]))
    if r.returncode or "warning" in r.stderr: print(r.stderr[:900])
    bad += r.returncode != 0
raise SystemExit(bad)

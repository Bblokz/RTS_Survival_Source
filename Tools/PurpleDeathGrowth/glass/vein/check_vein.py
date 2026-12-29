"""Compiles the vein with dxc, without Unreal, beside the wet skin (Body = MF_PD_Skin): instructions and texture reads."""
import re, subprocess
from vein_common import *
DXC = "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/ThirdParty/ShaderConductor/Win64/dxc.exe"
bad = 0
for name in ("Body", "Vein"):
    code, ins, outs = C.NODES[name]
    h = C.PARAM + "cbuffer E { float4 cSun; };\n" + "".join("Texture2D g%s; SamplerState g%sSampler;\n" % (n, n) for n, k, _ in ins if k == "T")
    h += "cbuffer C { %s };\n" % " ".join("%s c%s;" % (C.KIND[k], n) for n, k, _ in ins if k != "T") + C.function(name)
    args = ["g%s, g%sSampler" % (n, n) if k == "T" else ("p.xy" if n == "Uv" else "c" + n) for n, k, _ in ins] + ["o" + n for n, _ in outs]
    h += "float4 main(float4 p : P0, float3 cam : P1, float3 a : P2, float3 b : P3, float3 c : P4) : SV_Target {\nFParam Pa; Pa.CameraVector = cam; Pa.TangentToWorld = float3x3(a, b, c); View.MaterialTextureDerivativeMultiply = 1; View.AtmosphereLightDirection[0] = cSun;\n"
    h += "".join("%s o%s = 0;\n" % (C.KIND[k], n) for n, k in outs)
    h += "float3 col = Fn%s(%s, Pa);\nreturn dot(col, 1) + %s; }\n" % (name, ", ".join(args), " + ".join("dot(o%s, 1)" % n if k > 1 else "o" + n for n, k in outs))
    f = OUT + name; open(f + ".hlsl", "w").write(h)
    r = subprocess.run([DXC, "-T", "ps_6_0", "-E", "main", "-HV", "2021", f + ".hlsl", "-Fc", f + ".txt"], capture_output=True, text=True)
    asm = open(f + ".txt").read() if r.returncode == 0 else ""
    print("%-6s %s instructions %d reads %d" % (name, "ok" if r.returncode == 0 else "FAILED", len(re.findall(r"^\s+(%\d+ = |call|br )", asm, re.M)), len(re.findall(r"call .*dx\.op\.(?:sample|textureLoad)", asm))))
    if r.returncode or "warning" in r.stderr: print(r.stderr[:1500])
    bad += r.returncode != 0
    for e in (".hlsl", ".txt"):
        if os.path.exists(f + e): os.remove(f + e)
raise SystemExit(bad)

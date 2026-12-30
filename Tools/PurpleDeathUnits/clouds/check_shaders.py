"""Compiles every node of the clouds with dxc, without Unreal: typing errors in seconds, instructions and texture reads."""
import os, re, subprocess, sys
sys.dont_write_bytecode = True
sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/clouds", "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/glass"]
from glass_common import B, KIND, PARAM
import cloud_shader as S
DXC = "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/ThirdParty/ShaderConductor/Win64/dxc.exe"
TMP = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/clouds/node"
bad = 0
for name, stage, code, ins, outs, kind in (("Swarm move", "vs", S.SWARM, S.SWARM_IN, S.SWARM_OUT, 3), ("Fog move", "vs", S.BANK_MOVE, S.BANK_MOVE_IN, [], 3), ("Glass", "ps", B.WET + S.GLASS, S.GLASS_IN, S.SURFACE_OUT, 3),
                                           ("Rust", "ps", B.WET + S.RUST, S.RUST_IN, S.RUST_OUT, 3), ("Fog", "ps", S.BANK % S.fog_noise(), S.BANK_IN, S.BANK_OUT, 1)):
    own = [("d%d" % i, n, k) for i, (n, k, v) in enumerate(ins) if v is None and k != "T"]
    h = PARAM + "Texture2D gMap; SamplerState gSmp; cbuffer C { float4 cSun; float4 cCam; %s };\n" % " ".join("%s c%s;" % (KIND[k], n) for n, k, v in ins if v is not None and k != "T")
    h += "%s Fn(%s) {\n%s\n}\n" % (KIND[kind], ", ".join(["Texture2D %s, SamplerState %sSampler" % (n, n) if k == "T" else "%s %s" % (KIND[k], n) for n, k, _ in ins] + ["inout %s %s" % (KIND[k], n) for n, k in outs] + ["FParam Parameters"]), code)
    args = ", ".join(["gMap, gSmp" if k == "T" else "c" + n if v is not None else next(d for d, m, _ in own if m == n) for n, k, v in ins] + ["o" + n for n, _ in outs] + ["Pa"])
    h += "float4 main(%s) : %s { FParam Pa; Pa.CameraVector = cCam.xyz; Pa.TangentToWorld = float3x3(1,0,0,0,1,0,0,0,1); Pa.WorldPosition_CamRelative = 0; View.MaterialTextureDerivativeMultiply = 1; View.AtmosphereLightDirection[0] = cSun;\n%s %s r = Fn(%s); return float4(dot(r, 1) %s, 0, 0, 1); }" % (
        ", ".join("%s %s : T%d" % (KIND[k], d, i) for i, (d, n, k) in enumerate(own)), "SV_Position" if stage == "vs" else "SV_Target", "".join("%s o%s = 0; " % (KIND[k], n) for n, k in outs), KIND[kind], args, "".join(" + dot(o%s, 1)" % n for n, _ in outs))
    open(TMP + ".hlsl", "w").write(h)
    r = subprocess.run([DXC, "-T", stage + "_6_0", "-E", "main", "-HV", "2021", TMP + ".hlsl", "-Fc", TMP + ".txt"], capture_output=True, text=True)
    asm = open(TMP + ".txt").read() if r.returncode == 0 else ""
    print("%-11s %s instructions %d reads %d" % (name, "ok" if r.returncode == 0 else "FAILED", len(re.findall(r"^\s+(%\d+ = |call|br )", asm, re.M)), len(re.findall(r"call .*dx\.op\.(?:sample|textureLoad)", asm))))
    if r.returncode or "warning" in r.stderr: print(r.stderr[:1200])
    bad += r.returncode != 0
for e in (".hlsl", ".txt"):
    if os.path.exists(TMP + e): os.remove(TMP + e)
raise SystemExit(bad)

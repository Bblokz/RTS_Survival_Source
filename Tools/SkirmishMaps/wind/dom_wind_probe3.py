"""Discovery run 3 (headless): non-default module inputs of the pack systems (distance culls, spawn, velocity)."""
import json
import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/wind/probe3.txt"
B = unreal.UECPScriptBridge
L = []
for n in ("NS_SplineDust", "NS_SandPush", "NS_DustParticles_01", "NS_DebriDust"):
    p = "/Game/DustAndSandStorm/SandStorm/Niagara/" + n
    summ = json.loads(B.dispatch("niagara", "get_niagara_summary", json.dumps({"system_path": p})))
    for em in summ.get("emitters", []):
        j = json.loads(B.dispatch("niagara", "get_emitter_modules", json.dumps({"system_path": p, "emitter_name": em["name"]})))
        L.append("## %s/%s" % (n, em["name"]))
        for m in j.get("modules", []):
            ins = []
            for i in m.get("inputs", []):
                if i.get("source") != "default":
                    v = {k: i[k] for k in i if k not in ("name", "type", "description")}
                    ins.append("%s=%s" % (i["name"], json.dumps(v)))
            L.append("   %s %s | %s" % (m.get("section"), m.get("module"), "; ".join(ins)))
open(OUT, "w", encoding="utf-8").write("\n".join(L))

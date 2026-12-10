"""Discovery run (headless): UECP graph docs + the sand-storm pack's spline BP and user parameter defaults."""
import json
import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/wind/probe.txt"
lines = []
B = unreal.UECPScriptBridge
for q in ("synthesize graph", "build blueprint graph", "add component to blueprint", "set component property",
          "niagara set variable", "compile blueprint"):
    lines.append("== search %s\n%s" % (q, B.search_actions(q)[:3000]))
for cat, act in (("blueprint", "synthesize_graph"), ("blueprint", "build_blueprint_graph")):
    try:
        lines.append("== docs %s.%s\n%s" % (cat, act, B.action_docs(cat, act)[:20000]))
    except Exception as e:
        lines.append("docs fail %s %s" % (act, e))
for bp in ("/Game/DustAndSandStorm/SandStorm/BluePrints/BP_SplineDust",):
    for g in ("EventGraph", "UserConstructionScript"):
        lines.append("== graph %s %s\n%s" % (bp, g, B.dispatch("blueprint", "get_blueprint_graph", json.dumps(
            {"blueprint_path": bp, "graph_name": g, "detail": "summary"}))[:4000]))
for n in ("NS_SplineDust", "NS_SandPush", "NS_DustParticles_01", "NS_DebriDust"):
    p = "/Game/DustAndSandStorm/SandStorm/Niagara/" + n
    lines.append("== niagara %s\n%s" % (n, B.dispatch("niagara", "get_niagara_detailed_summary", json.dumps(
        {"system_path": p}))[:12000]))
open(OUT, "w", encoding="utf-8").write("\n".join(lines))

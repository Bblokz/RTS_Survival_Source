"""Discovery run 2 (headless): synthesize ops, the pack spline BP's variables/graph, emitter setups of the pack systems."""
import json
import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/wind/probe2.txt"
B = unreal.UECPScriptBridge
L = []
for cat in ("blueprint_synthesize_ops", "component", "spline"):
    try:
        L.append("== catdocs %s\n%s" % (cat, B.action_docs(cat, "")[:9000]))
    except Exception as e:
        L.append("catdocs fail %s %s" % (cat, e))
for act in ("add_component", "edit_component_property", "add_spline_component", "add_variable", "set_spline_points"):
    for cat in ("component", "blueprint", "spline"):
        try:
            d = B.action_docs(cat, act)
            if '"ok":true' in d:
                L.append("== docs %s.%s\n%s" % (cat, act, d[:3000]))
        except Exception:
            pass
bp = "/Game/DustAndSandStorm/SandStorm/BluePrints/BP_SplineDust"
L.append("== graph full\n" + B.dispatch("blueprint", "get_blueprint_graph", json.dumps(
    {"blueprint_path": bp, "graph_name": "UserConstructionScript", "detail": "full"}))[:16000])
cdo = unreal.get_default_object(unreal.load_object(None, bp + ".BP_SplineDust_C"))
for v in ("SandNoise", "SandNoiseScale", "Contrast", "Emessive", "Particle_SpawnRate", "Smoke_SpawnRate", "particleAlpha",
          "ParticleSizeScale", "SmokeSizeScale", "ColorMaximum", "ColorMinimum", "Color Maximum", "Color Minimum"):
    try:
        L.append("cdo %s = %s" % (v, cdo.get_editor_property(v)))
    except Exception as e:
        L.append("cdo %s fail" % v)
for n in ("NS_SplineDust", "NS_SandPush", "NS_DustParticles_01"):
    p = "/Game/DustAndSandStorm/SandStorm/Niagara/" + n
    summ = json.loads(B.dispatch("niagara", "get_niagara_summary", json.dumps({"system_path": p})))
    for em in summ.get("emitters", []):
        r = B.dispatch("niagara", "get_emitter_modules", json.dumps({"system_path": p, "emitter_name": em["name"]}))
        L.append("== modules %s/%s\n%s" % (n, em["name"], r[:7000]))
open(OUT, "w", encoding="utf-8").write("\n".join(L))

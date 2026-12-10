import unreal, json
out = []
for cat, act in (("component", "add_component"), ("component", "set_component_transform"), ("component", "edit_component_property"),
                 ("component", "set_component_cast_shadows"), ("component", "set_component_collision")):
    try:
        out.append("=== %s.%s\n%s" % (cat, act, unreal.UECPScriptBridge.action_docs(cat, act)))
    except Exception as e:
        out.append("=== %s.%s ERR %s" % (cat, act, e))
try:
    out.append("=== search collision\n" + unreal.UECPScriptBridge.search_actions("set component collision profile", 6))
    out.append("=== search attach\n" + unreal.UECPScriptBridge.search_actions("attach component parent in blueprint", 6))
    out.append("=== search material param\n" + unreal.UECPScriptBridge.search_actions("set component material blueprint", 6))
except Exception as e:
    out.append("search err %s" % e)
open("D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/ambient/docs.txt", "w", encoding="utf-8").write("\n".join(out))

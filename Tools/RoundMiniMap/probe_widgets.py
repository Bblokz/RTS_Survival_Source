import unreal, json
B = unreal.UECPScriptBridge
out = []
def call(cat, act, args):
    try:
        return B.dispatch(cat, act, json.dumps(args))
    except Exception as e:
        return "ERR %s" % e
MM = "/Game/RTS_Survival/Blueprints/GameUI/MiniMap/W_BP_MiniMap"
HUD = "/Game/RTS_Survival/Blueprints/GameUI/MainGameUI_HUD"
out.append("MM_TREE " + call("widget", "get_widget_tree", {"user_widget_path": MM}))
out.append("MM_IMG " + call("widget", "get_widget_properties", {"widget_path": MM, "widget_name": "MiniMapImg"}))
out.append("HUD_HIER " + call("widget", "get_widget_hierarchy", {"widget_path": HUD}))
open(r"D:/UE5Projects/RTS_Survival/Source/Tools/RoundMiniMap/probe_out.txt", "w", encoding="utf-8").write("\n\n".join(out))

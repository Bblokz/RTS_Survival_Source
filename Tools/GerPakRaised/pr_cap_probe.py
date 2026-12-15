import unreal, json
C = "/Game/RTS_Survival/Blueprints/Environment/CaptureObjects/GerPits/BP_CaptureGerPit_Pak40"
cls = unreal.EditorAssetLibrary.load_blueprint_class(C)
cdo = unreal.get_default_object(cls)
sup = cls
chain = []
while sup:
    chain.append(sup.get_name())
    try: sup = unreal.MathLibrary  # placeholder
    except Exception: pass
    break
unreal.log("PR_CAP class " + cls.get_name())
for name in dir(cdo):
    if name.startswith("_"): continue
    try:
        v = cdo.get_editor_property(name)
    except Exception:
        continue
    s = str(v)
    if len(s) < 300:
        unreal.log("PR_CAP prop %s = %s" % (name, s))
for graph in ("UserConstructionScript", "EventGraph"):
    try:
        r = unreal.UECPScriptBridge.dispatch("blueprint", "get_blueprint_graph", json.dumps({"blueprint_path": C, "graph_name": graph, "detail": "compact"}))
        unreal.log("PR_CAP graph %s %s" % (graph, r[:4000]))
    except Exception as ex:
        unreal.log("PR_CAP graph err %s" % ex)

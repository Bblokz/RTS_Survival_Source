import unreal, json
B = "/Game/RTS_Survival/Blueprints/Environment/CaptureObjects/GerPits/BP_CaptureGerPit_Base"
C = "/Game/RTS_Survival/Blueprints/Environment/CaptureObjects/GerPits/BP_CaptureGerPit_Pak40"
r = unreal.UECPScriptBridge.dispatch("blueprint", "get_blueprint_graph", json.dumps({"blueprint_path": B, "graph_name": "UserConstructionScript", "detail": "full"}))
open("D:/UE5Projects/RTS_Survival/Saved/GerPakRaised/cap_base_ucs.json", "w").write(r)
for q in ("variable", "default"):
    unreal.log("PR_CAP2 actions %s %s" % (q, unreal.UECPScriptBridge.search_actions(q)[:2500]))
cls = unreal.EditorAssetLibrary.load_blueprint_class(C)
cdo = unreal.get_default_object(cls)
for n in ("PitStaticMesh", "PitMesh", "GunOffset", "GunLocation", "Pit Mesh", "PitMaterialOverrides", "GunHeight", "DeckHeight"):
    try:
        unreal.log("PR_CAP2 var %s = %s" % (n, cdo.get_editor_property(n)))
    except Exception as ex:
        pass

import unreal as X
src=open("D:/UE5Projects/RTS_Survival/Saved/PbrAudit/normals_import.py").read().split("G=[g for g")[0]; exec(src)
for f,p in(("none/out/T_BigGenerator_N.png",B+"Meshes/Props/Generators/biggen/T_BigGenerator_N"),("none/out/T_PostApoBridges_N.png",B+"Meshes/Civilian/PostApoBriges/Material/T_PostApoBridges_N"),("atlas/out/T_PostApo_HouseAtlas_Normal.png",[i["normal"] for i in W["atlas"] if "HouseAtlas" in i["normal"]][0])):
    t=X.load_asset(p); pr={q:t.get_editor_property(q) for q in KEEP}; t=imp(O+"work/"+f,p,pr); assert all(t.get_editor_property(q)==pr[q] for q in pr); save(t)
o("FIX2 DONE %s"%FAILS)

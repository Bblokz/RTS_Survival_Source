import unreal as ue, traceback
try:
    T=[ue.load_asset(f"/Game/RTS_Survival/Blueprints/Environment/Berlin/Roads/Textures/T_BerlinRoad_{t}_{k}") for t in ("S_A","D_A","M_A") for k in ("BC","N","M")]
    if not all(T): raise RuntimeError("texture missing")
    for x in T: x.set_editor_property("never_stream",True)
    bad=[x.get_name() for x in T if not ue.EditorAssetLibrary.save_loaded_asset(x,False)]
    print("PBR STREAM FIXED" if not bad else "PBR NOT SAVED "+str(bad))
except Exception: print("PBR FAILED\n"+traceback.format_exc())

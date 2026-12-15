"""Raised Pak 40 pit: pin LOD screen sizes to the Flak 37 pit's (auto values drift between imports) and list the BXP's
WallHoleDamage settings. Headless -run=pythonscript -nullrhi."""
import unreal
M = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Meshes/"
BXP = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Ger_BXP_GerPit_Pak40"
sm = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)


def log(m):
    unreal.log("PR_LODS " + m)


def sizes(mesh):
    return [round(unreal.EditorStaticMeshLibrary.get_lod_screen_sizes(mesh)[i], 3) for i in range(mesh.get_num_lods())] \
        if hasattr(unreal.EditorStaticMeshLibrary, "get_lod_screen_sizes") else sm.get_lod_screen_sizes(mesh)


flak = unreal.load_asset(M + "SM_GerPit_Flak")
pak = unreal.load_asset(M + "SM_GerPit_Pak")
fs = list(sm.get_lod_screen_sizes(flak))
log("flak %s" % fs)
log("pak before %s" % list(sm.get_lod_screen_sizes(pak)))
log("subsystem lod methods " + ", ".join(n for n in dir(sm) if "screen" in n.lower() or "lod" in n.lower()))
if hasattr(sm, "set_lod_screen_sizes") and len(fs) == pak.get_num_lods():
    log("set -> %s" % sm.set_lod_screen_sizes(pak, fs))
    log("pak after %s" % list(sm.get_lod_screen_sizes(pak)))
    log("saved %s" % unreal.EditorAssetLibrary.save_asset(M + "SM_GerPit_Pak", only_if_is_dirty=False))
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
lib = unreal.SubobjectDataBlueprintFunctionLibrary
for h in sds.k2_gather_subobject_data_for_blueprint(unreal.load_asset(BXP)):
    o = lib.get_object(lib.get_data(h))
    if o is not None and "WallHole" in o.get_name():
        for p in ("settings", "hole_settings", "wall_settings", "target_mesh_tag", "bEnabled"):
            try:
                log("wallhole %s = %s" % (p, o.get_editor_property(p)))
            except Exception:
                pass
        log("wallhole props " + ", ".join(n for n in dir(o) if not n.startswith("_") and "wall" in n.lower() or "hole" in n.lower())[:600])

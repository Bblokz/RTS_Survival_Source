"""The experimental live-track Tiger uses the converted chassis mesh of the regular Tiger H1 (run_py.sh)."""
import unreal
T = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger/"
sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
lib = unreal.SubobjectDataBlueprintFunctionLibrary


def track_mesh(path):
    bp = unreal.load_asset(path)
    for handle in sub.k2_gather_subobject_data_for_blueprint(bp):
        o = lib.get_object_for_blueprint(lib.get_data(handle), bp)
        if o and o.get_name().startswith("TrackMesh"):
            return bp, o


_, regular = track_mesh(T + "Ger_Vehicle_TigerH1")
bp, mine = track_mesh(T + "LiveTracks/Ger_Vehicle_TigerH1_LiveTracks")
mine.set_editor_property("skeletal_mesh_asset", regular.get_editor_property("skeletal_mesh_asset"))
mine.set_editor_property("override_materials", regular.get_editor_property("override_materials"))
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
print("ZZ saved", unreal.EditorAssetLibrary.save_loaded_asset(bp, False), mine.get_editor_property("skeletal_mesh_asset").get_name())

"""AnimBp_T26 keeps its graph for the turret and gun, and gets the wheels and links from UTrackLinkAnimInstance (run_py.sh)."""
import unreal
path = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Light/T26/AnimBp_T26"
asset = unreal.load_asset(path)
unreal.BlueprintEditorLibrary.reparent_blueprint(asset, unreal.TrackLinkAnimInstance)
unreal.BlueprintEditorLibrary.compile_blueprint(asset)
kind = unreal.load_object(None, path + ".AnimBp_T26_C")
print("ZZ is a track link class:", isinstance(unreal.get_default_object(kind), unreal.TrackLinkAnimInstance), "saved", unreal.EditorAssetLibrary.save_loaded_asset(asset, False))

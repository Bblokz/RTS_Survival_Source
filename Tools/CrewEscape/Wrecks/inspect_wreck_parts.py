# Headless: lists each wreck BP's static mesh components with physics and collision settings.
# Run via run_headless.sh; output lines start with "CEW_PARTS". Used to find why some wreck turrets fall through the
# landscape (MS-1, BT-7, T-26 family).
import unreal

WRECKS = [
    "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Light/MS1/Env_Dest_MS1",
]


def find_wrecks():
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    found = list(WRECKS)
    for name in ["Env_Dest_Bt-7", "Env_Dest_Bt-7-4", "Env_Dest_T26", "Env_Dest_PZIV_G", "Env_Dest_T34"]:
        data = registry.get_assets_by_package_name  # noqa: keep API reference
        assets = unreal.EditorAssetLibrary.list_assets("/Game/RTS_Survival/Blueprints/GroundVehicles", recursive=True)
        for path in assets:
            if path.split(".")[-1] == name:
                found.append(path.split(".")[0])
                break
    return found


def describe(bp_path):
    bp = unreal.load_asset(bp_path)
    if bp is None:
        unreal.log("CEW_PARTS missing " + bp_path)
        return
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    handles = subsystem.k2_gather_subobject_data_for_blueprint(bp)
    for handle in handles:
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)
        if not isinstance(obj, unreal.PrimitiveComponent):
            continue
        mesh = ""
        if isinstance(obj, unreal.StaticMeshComponent):
            sm = obj.get_editor_property("static_mesh")
            mesh = sm.get_name() if sm else "none"
        body = obj.get_editor_property("body_instance")
        unreal.log("CEW_PARTS bp=%s comp=%s class=%s mesh=%s simulate=%s profile=%s collision=%s mobility=%s" % (
            bp_path.split("/")[-1], obj.get_name(), obj.get_class().get_name(), mesh,
            body.get_editor_property("simulate_physics"), obj.get_collision_profile_name(),
            obj.get_collision_enabled(), obj.get_editor_property("mobility")))


for path in find_wrecks():
    describe(path)
unreal.log("CEW_PARTS done")

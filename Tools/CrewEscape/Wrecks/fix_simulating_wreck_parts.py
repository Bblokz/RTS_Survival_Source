# Headless: finds wreck BPs (Env_Dest_*) whose static mesh parts simulate physics from spawn. Those turrets fall through
# the landscape (seen on MS-1, BT-7, T-26 wrecks), taking their crew hatches with them. The cook-off turret toss turns
# physics on itself, so a wreck part never needs it at spawn.
# Env CEW_FIX=1 turns simulate physics off on those parts and saves; otherwise it only reports. Lines start "CEW_SIM".
import os
import unreal

FIX = os.environ.get("CEW_FIX", "0") == "1"
ROOT = "/Game/RTS_Survival/Blueprints"

subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
registry = unreal.AssetRegistryHelpers.get_asset_registry()
filter_ = unreal.ARFilter(package_paths=[ROOT], recursive_paths=True,
                          class_paths=[unreal.TopLevelAssetPath("/Script/Engine", "Blueprint")])
checked = 0
for data in registry.get_assets(filter_):
    name = str(data.asset_name)
    if not name.startswith("Env_Dest"):
        continue
    path = str(data.package_name)
    bp = unreal.load_asset(path)
    if bp is None:
        continue
    checked += 1
    changed = []
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(bp):
        sub = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(sub)
        if not isinstance(obj, unreal.StaticMeshComponent):
            continue
        body = obj.get_editor_property("body_instance")
        if not body.get_editor_property("simulate_physics"):
            continue
        mesh = obj.get_editor_property("static_mesh")
        has_body = False
        if mesh is not None:
            setup = mesh.get_editor_property("body_setup")
            has_body = setup is not None and len(setup.get_editor_property("agg_geom").get_editor_property("convex_elems")) \
                + len(setup.get_editor_property("agg_geom").get_editor_property("box_elems")) \
                + len(setup.get_editor_property("agg_geom").get_editor_property("sphere_elems")) > 0
        unreal.log("CEW_SIM simulating bp=%s comp=%s mesh=%s simple_collision=%s" % (
            name, obj.get_name(), mesh.get_name() if mesh else "none", has_body))
        if FIX:
            body.set_editor_property("simulate_physics", False)
            obj.set_editor_property("body_instance", body)
            changed.append(obj.get_name())
    if FIX and changed:
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        saved = unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
        unreal.log("CEW_SIM fixed bp=%s parts=%s saved=%s" % (name, ",".join(changed), saved))
unreal.log("CEW_SIM done checked=%d fix=%s" % (checked, FIX))

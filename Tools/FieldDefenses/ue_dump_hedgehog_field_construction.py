# Read-only: dumps the scavengers' hedgehog field construction Blueprints (components, nav, collision, crush graph
# calls) and the hedgehog meshes' bounds, to set up the HQ hedgehog line like the single hedgehogs.
# Run headless: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -unattended -NullRHI
import unreal

BLUEPRINTS = [
    "/Game/RTS_Survival/Blueprints/Squads/FieldConstructions/Ger_Hedgehog_FieldConstruction",
    "/Game/RTS_Survival/Blueprints/Squads/FieldConstructions/Rus_Hedgehog_FieldConstruction",
    "/Game/RTS_Survival/Blueprints/Squads/FieldConstructions/Ger_BarbedWire_FieldConstruction",
]
MESHES = [
    "/Game/RTS_Survival/Meshes/Military/Barriers/SM_RTS_Barrier_TankTrap_Hedgehog",
    "/Game/RTS_Survival/Meshes/Military/Barriers/SM_RTS_Barrier_TankTrap_Hedgehog2",
]
PROPS = ["area_class", "fail_safe_extent", "b_use_fail_safe_extent", "collision_profile_name", "static_mesh",
         "relative_location", "relative_rotation", "relative_scale3d", "can_ever_affect_navigation",
         "b_can_ever_affect_navigation", "generate_overlap_events", "health", "max_health"]


def log(message):
    unreal.log("HEDGEHOG_DUMP " + message)


def dump_object_props(prefix, obj):
    for prop in PROPS:
        try:
            log("{} {} = {}".format(prefix, prop, obj.get_editor_property(prop)))
        except Exception:
            pass


def dump_blueprint(path):
    blueprint = unreal.load_asset(path)
    if blueprint is None:
        log("missing " + path)
        return
    generated = unreal.BlueprintEditorLibrary.generated_class(blueprint)
    cdo = unreal.get_default_object(generated)
    log("=== {} class={} parent={}".format(path, generated.get_name(), unreal.BlueprintEditorLibrary.get_blueprint_parent_class(blueprint) if hasattr(unreal.BlueprintEditorLibrary, "get_blueprint_parent_class") else "?"))
    dump_object_props("CDO", cdo)
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    handles = subsystem.k2_gather_subobject_data_for_blueprint(blueprint)
    for handle in handles:
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
        component = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)
        if component is None:
            continue
        log("component {} : {}".format(component.get_name(), component.get_class().get_name()))
        dump_object_props("  " + component.get_name(), component)
        if isinstance(component, unreal.PrimitiveComponent):
            try:
                log("  {} collision_enabled={} object_type={}".format(
                    component.get_name(), component.get_collision_enabled(), component.get_collision_object_type()))
            except Exception as error:
                log("  collision read failed " + str(error))


def dump_mesh(path):
    mesh = unreal.load_asset(path)
    if mesh is None:
        log("missing mesh " + path)
        return
    bounds = mesh.get_bounding_box()
    log("mesh {} min={} max={} convex={} boxes={}".format(
        path, bounds.min, bounds.max,
        unreal.EditorStaticMeshLibrary.get_convex_collision_count(mesh) if hasattr(unreal.EditorStaticMeshLibrary, "get_convex_collision_count") else "?",
        unreal.EditorStaticMeshLibrary.get_simple_collision_count(mesh)))


for blueprint_path in BLUEPRINTS:
    try:
        dump_blueprint(blueprint_path)
    except Exception as error:
        log("failed {} {}".format(blueprint_path, error))
for mesh_path in MESHES:
    dump_mesh(mesh_path)

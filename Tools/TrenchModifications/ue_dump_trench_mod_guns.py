# Read-only: dumps, per pit turret Blueprint, the component templates as that Blueprint overrides them (gun mesh,
# crew meshes, transforms) with the bounds and sockets of the gun meshes; the trench positions reuse these turrets.
# Run headless: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -unattended -NullRHI
import os
import unreal

OUT_PATH = os.path.join(unreal.Paths.project_saved_dir(), "ClaudeExports", "TrenchModifications", "guns_dump.txt")
PITS = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/"
TURRETS = [
    PITS + "GerPits/TwinMG42Pit/Turrets/Ger_BP_EmbTurret_TwinMG42",
    PITS + "RusDShKPit/Turrets/RTS_BP_EmbTurret_RusDShKPit",
    PITS + "GerPits/Turrets/RTS_BP_EmbTurret_GerPit_Panzerschreck",
    PITS + "GerPits/Turrets/RTS_BP_EmbTurret_GerPit_Mortar",
    PITS + "GerPits/Turrets/RTS_BP_EmbTurret_GerPit_Puppchen",
    "/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/Turrets/Ger_BP_EmbTurret_HQ_MG42",
    "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Sdkfz251_MortarTW/Turrets/Ger_EmbTurret_251MortarTW",
    "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Sdkfz-250/Ger_EmbTurret_MG34_Sdkfz250",
    PITS + "RusAmpulometPit/Turrets/RTS_BP_EmbTurret_RusAmpulometPit",
]
PROPS = ["skeletal_mesh_asset", "static_mesh", "anim_class", "relative_location", "relative_rotation",
         "relative_scale3d", "component_tags", "visible", "hidden_in_game", "crew_tag", "crew_attach_socket"]
CDO_PROPS = ["rotation_speed", "turret_height", "max_pitch", "min_pitch", "b_is_assault_turret"]
LINES = []


def log(message):
    LINES.append(message)
    unreal.log("TRENCHMOD_GUNS " + message)


def dump_mesh(mesh):
    log("    mesh {} bounds={}".format(mesh.get_path_name(), mesh.get_bounds()))
    try:
        for index in range(mesh.num_sockets()):
            socket = mesh.get_socket_by_index(index)
            log("    socket {} bone={} loc={} rot={}".format(
                socket.get_editor_property("socket_name"), socket.get_editor_property("bone_name"),
                socket.get_editor_property("relative_location"), socket.get_editor_property("relative_rotation")))
    except Exception as error:
        log("    sockets failed " + str(error))


def dump_blueprint(path):
    blueprint = unreal.load_asset(path)
    if blueprint is None:
        log("missing " + path)
        return
    generated = unreal.BlueprintEditorLibrary.generated_class(blueprint)
    log("=== {} class={}".format(path, generated.get_name()))
    cdo = unreal.get_default_object(generated)
    for prop in CDO_PROPS:
        try:
            log("CDO {} = {}".format(prop, cdo.get_editor_property(prop)))
        except Exception:
            pass
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
        component = unreal.SubobjectDataBlueprintFunctionLibrary.get_object_for_blueprint(data, blueprint)
        if component is None or not isinstance(component, unreal.ActorComponent):
            continue
        log("  component {} : {}".format(component.get_name(), component.get_class().get_name()))
        for prop in PROPS:
            try:
                log("    {} = {}".format(prop, component.get_editor_property(prop)))
            except Exception:
                pass
        if isinstance(component, unreal.SkeletalMeshComponent):
            mesh = component.get_editor_property("skeletal_mesh_asset")
            if mesh is not None and "Soldier" not in mesh.get_name():
                dump_mesh(mesh)
        if isinstance(component, unreal.StaticMeshComponent):
            mesh = component.get_editor_property("static_mesh")
            if mesh is not None:
                log("    static mesh {} box={}".format(mesh.get_path_name(), mesh.get_bounding_box()))


for turret_path in TURRETS:
    try:
        dump_blueprint(turret_path)
    except Exception as error:
        log("failed {} {}".format(turret_path, error))

os.makedirs(os.path.dirname(OUT_PATH), exist_ok=True)
with open(OUT_PATH, "w", encoding="utf-8") as handle:
    handle.write("\n".join(LINES))
unreal.log("TRENCHMOD_GUNS written " + OUT_PATH)

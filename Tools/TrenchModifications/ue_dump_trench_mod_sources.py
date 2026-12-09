# Read-only: dumps what the trench modification positions are built from: the pit turret Blueprints (components,
# meshes, crew), the bones and sockets of their gun meshes, the sockets of the trench kit pieces and the saved HQ
# training layout of both German factions.
# Run headless: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -unattended -NullRHI
import os
import unreal

OUT_PATH = os.path.join(unreal.Paths.project_saved_dir(), "ClaudeExports", "TrenchModifications", "sources_dump.txt")
PITS = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/"
TURRETS = [
    PITS + "GerPits/TwinMG42Pit/Turrets/Ger_BP_EmbTurret_TwinMG42",
    PITS + "GerPits/TwinMG42Pit/Turrets/Ger_BP_EmbTurret_TwinMG42_Left",
    PITS + "RusDShKPit/Turrets/RTS_BP_EmbTurret_RusDShKPit",
    PITS + "GerPits/Turrets/RTS_BP_EmbTurret_GerPit_Panzerschreck",
    PITS + "GerPits/Turrets/RTS_BP_EmbTurret_GerPit_Mortar",
    PITS + "GerPits/Turrets/RTS_BP_EmbTurret_GerPit_Puppchen",
]
TRENCH_MESHES = [
    "/Game/RTS_Survival/Blueprints/Environment/Trenches/FieldTrench/Meshes/SM_FieldTrench_Straight_250_A",
    "/Game/RTS_Survival/Blueprints/Environment/Trenches/FieldTrench/Meshes/SM_FieldTrench_Straight_125",
    "/Game/RTS_Survival/Blueprints/Environment/Trenches/FieldTrench/Meshes/SM_FieldTrench_End",
    "/Game/RTS_Survival/Blueprints/Environment/Trenches/FieldTrench/Meshes/SM_FieldTrench_Tee",
    "/Game/RTS_Survival/Blueprints/Environment/Trenches/SovFieldTrench/Meshes/SM_SovFieldTrench_Straight_250_A",
]
LAYOUT = "/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/DA_TrainingLayout"
COMPONENT_PROPS = ["skeletal_mesh_asset", "static_mesh", "anim_class", "relative_location", "relative_rotation",
                   "relative_scale3d", "component_tags", "visible", "hidden_in_game", "child_actor_class",
                   "crew_tag", "crew_attach_socket", "b_keep_crew_blueprint_offset", "reload_settings"]
LINES = []


def log(message):
    LINES.append(message)
    unreal.log("TRENCHMOD_DUMP " + message)


def dump_props(prefix, obj, props):
    for prop in props:
        try:
            log("{} {} = {}".format(prefix, prop, obj.get_editor_property(prop)))
        except Exception:
            pass


def dump_skeletal_mesh(mesh):
    if mesh is None:
        return
    log("  skeletal mesh {} bounds={}".format(mesh.get_path_name(), mesh.get_bounds()))
    skeleton = mesh.get_editor_property("skeleton")
    log("  skeleton {}".format(skeleton.get_path_name() if skeleton else None))
    try:
        for index in range(mesh.num_sockets()):
            socket = mesh.get_socket_by_index(index)
            log("  socket {} bone={} loc={} rot={}".format(
                socket.get_editor_property("socket_name"), socket.get_editor_property("bone_name"),
                socket.get_editor_property("relative_location"), socket.get_editor_property("relative_rotation")))
    except Exception as error:
        log("  sockets failed " + str(error))
    try:
        ref = unreal.ReferenceSkeleton() if False else None
        names = unreal.SkeletalMeshEditorSubsystem and None
    except Exception:
        pass


def dump_blueprint(path):
    blueprint = unreal.load_asset(path)
    if blueprint is None:
        log("missing " + path)
        return
    generated = unreal.BlueprintEditorLibrary.generated_class(blueprint)
    log("=== {} class={}".format(path, generated.get_name()))
    dump_props("CDO", unreal.get_default_object(generated),
               ["b_is_fixed_emplacement", "b_track_yaw_on_turret", "rotation_speed"])
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    seen_meshes = []
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
        component = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)
        if component is None:
            continue
        log("component {} : {}".format(component.get_name(), component.get_class().get_name()))
        dump_props("  " + component.get_name(), component, COMPONENT_PROPS)
        if isinstance(component, unreal.SkeletalMeshComponent):
            mesh = component.get_editor_property("skeletal_mesh_asset")
            if mesh is not None and mesh not in seen_meshes:
                seen_meshes.append(mesh)
                dump_skeletal_mesh(mesh)
        if isinstance(component, unreal.StaticMeshComponent):
            mesh = component.get_editor_property("static_mesh")
            if mesh is not None:
                log("  static mesh bounds {}".format(mesh.get_bounding_box()))


def dump_trench_mesh(path):
    mesh = unreal.load_asset(path)
    if mesh is None:
        log("missing mesh " + path)
        return
    bounds = mesh.get_bounding_box()
    log("trench mesh {} min={} max={}".format(path, bounds.min, bounds.max))
    component = unreal.StaticMeshComponent()
    component.set_static_mesh(mesh)
    for name in component.get_all_socket_names():
        transform = component.get_socket_transform(name, unreal.RelativeTransformSpace.RTS_COMPONENT)
        log("  socket {} loc={} rot={}".format(name, transform.translation, transform.rotation.rotator()))
    for index, material in enumerate(mesh.static_materials):
        log("  material {} {}".format(index, material.material_interface.get_path_name()
                                      if material.material_interface else None))


def dump_layout():
    layout = unreal.load_asset(LAYOUT)
    if layout is None:
        log("missing layout")
        return
    factions = layout.get_editor_property("faction_layouts")
    for faction, faction_layout in factions.items():
        buildings = faction_layout.get_editor_property("buildings")
        for building, building_layout in buildings.items():
            if "Hq" not in str(building) and "HQ" not in str(building):
                continue
            for sub_section in building_layout.get_editor_property("sub_sections"):
                slots = []
                for slot in sub_section.get_editor_property("slots"):
                    unit_type = str(slot.get_editor_property("unit_type"))
                    if "BUILDING_EXPANSION" in unit_type:
                        slots.append(str(slot.get_editor_property("field_defense_type")).split(".")[-1])
                    elif "NONE" in unit_type:
                        slots.append("-")
                    else:
                        slots.append(unit_type.split(".")[-1])
                log("layout {} {} tab '{}' : {}".format(
                    faction, building, sub_section.get_editor_property("display_name"), slots))


for turret_path in TURRETS:
    try:
        dump_blueprint(turret_path)
    except Exception as error:
        log("failed {} {}".format(turret_path, error))
for mesh_path in TRENCH_MESHES:
    try:
        dump_trench_mesh(mesh_path)
    except Exception as error:
        log("failed {} {}".format(mesh_path, error))
try:
    dump_layout()
except Exception as error:
    log("layout failed " + str(error))

os.makedirs(os.path.dirname(OUT_PATH), exist_ok=True)
with open(OUT_PATH, "w", encoding="utf-8") as handle:
    handle.write("\n".join(LINES))
unreal.log("TRENCHMOD_DUMP written " + OUT_PATH)

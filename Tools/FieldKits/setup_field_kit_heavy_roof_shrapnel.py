"""Unreal Python authoring for the Twin Roof Shrapnel Cannon field kit (concept RH_B, owner's pick 2026-12-15) on every
King Tiger and Jagdpanther variant. Docs: Source/Docs/Units/FieldKit_RoofShrapnel.md ("Twin roof shrapnel cannon").

Runs in a throwaway editor (not the shared one), one step list per run:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -nullrhi -unattended -nosplash
    -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding
    "-ExecCmds=py D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/setup_field_kit_heavy_roof_shrapnel.py <steps>"
Steps (default: gunner sockets mounts effect):
  art       imports the cradle plate (Saved/RoofShrapnelTwin/SM_RoofShrapnelTwin_Cradle.fbx from
            Source/Tools/RoofShrapnelTwin/rt_cradle.py). Run it alone first: the C++ station finds the mesh at startup.
  gunner    Ger_EIT_TwinRoofShrapnel (AEmbeddedTwinShrapnelTurret) with the roof kit's Scavenger and barrel mesh
  sockets   spawns each host variant, traces its roof at the mount spot and writes KitTwinRoofShrapnel (the gunner's
            feet, HatchDepth under the roof) on the King Tiger turret meshes and the Jagdpanther hull meshes
  mounts    TwinRoofShrapnelMount on TigerII, JagdPanther and JagdPanther_Flamer (the others inherit)
  effect    TEBP_Ger_FieldKitHeavyRoofShrapnel
  shared    icon, research (Radix Fuel Expansion slot 13), buttons, techmap. Hold
            Saved/AgentLocks/fieldkit_shared_assets.lockdir while it runs.
Grep FIELDKIT_SETUP / TWIN_KIT in the log.
"""
from pathlib import Path
import sys
import traceback

import unreal as u

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import setup_field_kit_roof_grenade as kit  # noqa: E402

ASSETS = u.EditorAssetLibrary
VEH = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/"
TIGER = VEH + "TigerII/Ger_Vehicle_TigerII"
JAGD = VEH + "JagdPanther/"
CRADLE_FBX = "D:/UE5Projects/RTS_Survival/Saved/RoofShrapnelTwin/SM_RoofShrapnelTwin_Cradle.fbx"
CRADLE = kit.GERMAN + "/SM_RoofShrapnelTwin_Cradle"
PAINT = kit.GERMAN + "/MI_RoofShrapnel"
BARREL = kit.GERMAN + "/SM_RoofShrapnel"
# Gunner stands in a roof hatch: feet this far under the roof the station's base sits on (C++ Twin::HatchDepth).
HATCH_DEPTH = 55.0
# Behind the pivot: the swivel's half depth at 0.55 (86 * 0.55) plus 40 cm (concept RH_B).
GUNNER_BEHIND = 87.0
# Mount spot (the gun pivot) in vehicle space at the turret's rest yaw, from roof profiles (Tools/RoofShrapnelTwin/
# rt_profile.py): the gunner circles the pivot at GUNNER_BEHIND as the gun traverses, so that whole circle stays on the
# roof. King Tiger: flat turret roof (322 cm) from x +40 to -160. Jagdpanther, Flamer, Pfeil: flat casemate roof
# (238 cm) from x +100 to -80. Bollwerk: its small turret takes the casemate's front left, so the twin sits on the
# armoured rear deck (170 cm, x -140 to -320).
HOSTS = [
    # (blueprint, mount mesh: ("turret", component) or ("hull", component), vehicle-space x, y, fallback roof height)
    (TIGER, ("turret", "MainMesh"), -70.0, 0.0, None),
    (TIGER + "_105", ("turret", "MainMesh"), -70.0, 0.0, None),
    # The Rocketeer turret mesh has no complex collision: same turret body, so the King Tiger's roof height.
    (TIGER + "_Rocketeer", ("turret", "MainMesh"), -70.0, 0.0, 321.9),
    (JAGD + "Ger_Vehicle_JagdPanther", ("hull", "Hull"), 10.0, 0.0, None),
    (JAGD + "Bollwerk/Ger_Vehicle_JagdPanther_Bollwerk", ("hull", "Hull"), -230.0, 0.0, None),
    (JAGD + "Flamer/Ger_Vehicle_JagdPanther_Flamer", ("hull", "Hull"), 10.0, 0.0, None),
    (JAGD + "Pfeil/Ger_Vehicle_JagdPanther_Pfeil", ("hull", "Hull"), 10.0, 0.0, None),
]

kit.KIT_TECH = "Tech_FieldKit_HeavyRoofShrapnel"
kit.GUNNER = kit.GERMAN + "/Ger_EIT_TwinRoofShrapnel"
# Variants inherit: the 105 and Rocketeer from TigerII, Bollwerk and Pfeil from JagdPanther. The Flamer is its own base.
kit.KIT_HOSTS = [TIGER, JAGD + "Ger_Vehicle_JagdPanther", JAGD + "Flamer/Ger_Vehicle_JagdPanther_Flamer"]
kit.KIT_MOUNT_NAME = "TwinRoofShrapnelMount"
kit.SOCKET_NAME = "KitTwinRoofShrapnel"
kit.TURRETS_WITHOUT_MOUNT = {}
kit.TANK_SUBTYPES = ["Tank_KingTiger", "Tank_Tiger105", "Tank_JagdPanther"]
kit.EFFECT_NAME = "TEBP_Ger_FieldKitHeavyRoofShrapnel"
kit.RESEARCH_TITLE = "<Text_Title>Field Kit: Twin Roof Shrapnel Cannon</>"
kit.RESEARCH_TEXT = ("A Scavenger operates a twin-barrel shrapnel cannon on the roof of every King Tiger and Jagdpanther, "
                     "including all variants. The barrels fire in turn, a fan of shrapnel at nearby infantry, out to "
                     "12.5 m. \\n<Text_sExp>Field kit:</> fitted to vehicles already built and to every new one, for "
                     "this mission only")
kit.RESEARCH_COMPONENT = "HeavyRoofShrapnelKitResearch"
kit.RESEARCH_INDEX = 13
kit.ICON = kit.ICON.replace("RoofGrenadeLauncher", "TwinRoofShrapnel")
kit.PLACEHOLDER_ICON = kit.ICON.replace("TwinRoofShrapnel", "RoofShrapnel")


def log(message):
    u.log("TWIN_KIT " + message)


def step_art():
    task = u.AssetImportTask()
    task.filename = CRADLE_FBX
    task.destination_path = kit.GERMAN
    task.destination_name = CRADLE.split("/")[-1]
    task.automated = task.replace_existing = True
    task.save = False
    options = u.FbxImportUI()
    options.import_mesh = True
    options.import_materials = False
    options.import_textures = False
    options.import_as_skeletal = False
    options.static_mesh_import_data.combine_meshes = True
    options.static_mesh_import_data.auto_generate_collision = False
    task.options = options
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = u.load_asset(CRADLE)
    if mesh is None:
        kit.fail("cradle import")
        return
    mesh.set_material(0, u.load_asset(PAINT))
    box = mesh.get_bounding_box()
    log(f"cradle bounds {box.min} {box.max}")
    kit.save(CRADLE, "SM_RoofShrapnelTwin_Cradle")


def step_gunner():
    if not ASSETS.does_asset_exist(CRADLE):
        kit.fail("run the art step first")
        return
    bp = kit.create_blueprint(kit.GUNNER, u.EmbeddedTwinShrapnelTurret)
    u.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = u.get_default_object(bp.generated_class())
    source = u.get_default_object(kit.generated_class(kit.SOLDIER_SOURCE)).get_editor_property("SoldierMesh")
    soldier = cdo.get_editor_property("SoldierMesh")
    soldier.set_skeletal_mesh_asset(source.get_skeletal_mesh_asset())
    kit.copy_properties(source, soldier, ["override_materials", "anim_class", "relative_location", "relative_rotation",
                                          "relative_scale3d"])
    soldier.set_editor_property("relative_location",
                                source.get_editor_property("relative_location") - u.Vector(GUNNER_BEHIND, 0, 0))
    cdo.get_editor_property("WeaponMesh").set_static_mesh(u.load_asset(BARREL))
    assert ASSETS.save_loaded_asset(bp, False)
    log(f"gunner soldier at {soldier.get_editor_property('relative_location')}")
    kit.save(kit.GUNNER, "Ger_EIT_TwinRoofShrapnel")


def find_mount_component(actor, kind, name):
    if kind == "hull":
        candidates = [actor]
    else:
        candidates = [c.get_editor_property("child_actor") for c in actor.get_components_by_class(u.ChildActorComponent)]
        candidates = [a for a in candidates if a is not None and isinstance(a, u.CPPTurretsMaster)]
    for owner in candidates:
        for component in owner.get_components_by_class(u.StaticMeshComponent):
            if component.get_name() == name:
                return component
    return None


# Only visible roof surfaces count, not selection or nav boxes.
ROOF_COMPONENTS = {"MainMesh", "Hull", "Turret"}


def trace_roof(world, x, y, top, host):
    hits = u.SystemLibrary.line_trace_multi(world, u.Vector(x, y, top + 1000), u.Vector(x, y, top - 600),
                                            u.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], u.DrawDebugTrace.NONE, True)
    found = (None, None)
    for hit in hits or []:
        t = hit.to_tuple()
        actor, component = t[9], t[10]
        mine = actor is not None and (actor == host or actor.get_attach_parent_actor() == host)
        log(f"  hit z {t[4].z - top + 400:.1f} actor {actor.get_name() if actor else None} "
            f"component {component.get_name() if component else None} mine {mine}")
        if mine and found[0] is None and (component is None or component.get_name() in ROOF_COMPONENTS):
            found = (t[4].z, f"{actor.get_name()}.{component.get_name() if component else None}")
    return found


def step_sockets():
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    origin = u.Vector(0, 0, 60000)
    written = {}
    for path, (kind, name), mx, my, fallback_roof in HOSTS:
        cls = ASSETS.load_blueprint_class(path)
        host = actors.spawn_actor_from_class(cls, origin, u.Rotator(0, 0, 0))
        try:
            component = find_mount_component(host, kind, name)
            if component is None:
                kit.fail(f"{path}: no {kind} {name}")
                continue
            mesh = component.static_mesh
            if fallback_roof is None:
                roof, hit = trace_roof(world, origin.x + mx, origin.y + my, origin.z + 400, host)
            else:
                roof, hit = origin.z + fallback_roof, "fallback"
            if roof is None:
                kit.fail(f"{path}: roof trace missed at ({mx},{my})")
                continue
            feet = u.Vector(origin.x + mx, origin.y + my, roof - HATCH_DEPTH)
            to_mesh = component.get_world_transform()
            local = to_mesh.inverse_transform_location(feet)
            scale = component.get_world_scale()
            log(f"{path.split('/')[-1]} roof {roof - origin.z:.1f} (hit {hit}) mesh {mesh.get_name()} local {local} "
                f"scale {scale}")
            previous = written.get(mesh.get_path_name())
            if previous:
                if (previous[0] - local).length() > 2.0:
                    kit.fail(f"{mesh.get_name()}: variants want different sockets {previous[0]} vs {local}")
                continue
            written[mesh.get_path_name()] = (local, scale)
        finally:
            actors.destroy_actor(host)
    for mesh_path, (local, scale) in written.items():
        mesh = u.load_asset(mesh_path.split(".")[0])
        socket = mesh.find_socket(kit.SOCKET_NAME)
        if socket is None:
            socket = u.StaticMeshSocket(mesh)
            socket.set_editor_property("socket_name", kit.SOCKET_NAME)
            mesh.add_socket(socket)
            socket = mesh.find_socket(kit.SOCKET_NAME)
        socket.set_editor_property("relative_location", u.Vector(round(local.x, 1), round(local.y, 1), round(local.z, 1)))
        socket.set_editor_property("relative_rotation", u.Rotator(0, 0, 0))
        # The station keeps its own size on a scaled mesh.
        socket.set_editor_property("relative_scale", u.Vector(1 / scale.x, 1 / scale.y, 1 / scale.z))
        mesh.modify()
        log(f"socket {kit.SOCKET_NAME} {local} on {mesh_path}")
        kit.save(mesh_path, mesh.get_name())


def step_research():
    """Refuses slot 13 when any ability of the expansion (not only research) already prefers it, then adds the research."""
    blueprint = u.load_asset(kit.FUEL_EXPANSION)
    for name, template, _ in kit.gather(blueprint):
        if name.startswith(kit.RESEARCH_COMPONENT):
            continue
        try:
            index = template.get_editor_property("PreferredAbilityIndex")
        except Exception:  # noqa: BLE001 - most components have no ability slot
            continue
        log(f"fuel expansion ability {name} slot {index}")
        if index == kit.RESEARCH_INDEX:
            kit.fail(f"fuel expansion {name} already uses slot {kit.RESEARCH_INDEX}")
            return
    kit.step_research()


STEPS = {"art": step_art, "gunner": step_gunner, "sockets": step_sockets, "mounts": kit.step_mounts,
         "effect": kit.step_effect, "icon": kit.step_icon, "research": step_research,
         "buttons": kit.step_buttons, "techmap": kit.step_techmap}
SHARED = ["icon", "research", "buttons", "techmap"]


def main(arguments):
    arguments = [a for a in arguments if not a.startswith("-")]
    selected = arguments or ["gunner", "sockets", "mounts", "effect"]
    if selected == ["shared"]:
        selected = SHARED
    for step in selected:
        log(f"step {step}")
        try:
            STEPS[step]()
        except Exception:  # noqa: BLE001 - one failing step must not hide the others
            kit.fail(f"step {step} raised {traceback.format_exc()}")
        if kit.FAILURES and step in SHARED:
            break
    log("RESULT " + ("PASS" if not kit.FAILURES else "FAIL " + " | ".join(f[:300] for f in kit.FAILURES)))


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    finally:
        u.SystemLibrary.quit_editor()

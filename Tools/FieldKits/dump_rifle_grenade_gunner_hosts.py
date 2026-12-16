"""Read-only dump for the Rifle-Grenade Gunner field kit (Docs/Units/FieldKit_RifleGrenadeGunner.md).

Writes Saved/FieldKits/RifleGrenadeGunner/hosts.json: per host Blueprint (StuG III, Marder, Panzerjager I, Wespe and
their variants) the parent class and every component template (mesh, child actor class, attach parent and socket,
relative transform); per turret Blueprint the same; per static mesh used the bounds, sockets and (downsampled)
vertices, for picking where the gunner stands. Also the gunner sources (sniper Kar98 gunner, Jager-Trupp riflemen).
Throwaway headless editor; nothing is saved:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -nullrhi
    "-ExecCmds=py D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/dump_rifle_grenade_gunner_hosts.py"
    -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding
"""
import json
import os
import traceback

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/FieldKits/RifleGrenadeGunner"
VEH = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle"
HOSTS = [
    VEH + "/Ger_Medium/Stug/Ger_Vehicle_StugIII",
    VEH + "/Ger_Light/Marder1/Ger_Vehicle_Marder",
    VEH + "/Ger_Light/Marder1/Ger_Vehicle_Marder_DualBarrel",
    VEH + "/Ger_Light/PanzerJager1/Ger_Vehicle_PanzerJager1",
    VEH + "/Ger_Light/PanzerJager1/Ger_Vehicle_PanzerJager1_AmbushShield",
    VEH + "/Ger_Light/PanzerJager1/Ger_Vehicle_PanzerJager1_MobileBattery",
    VEH + "/Ger_Light/PanzerJager1/Ger_Vehicle_PanzerJager_Laser",
    VEH + "/Ger_Light/Wespe/Ger_Vehicle_Wespe",
    VEH + "/Ger_Light/Wespe/Ger_Vehicle_Wespe_CamouflagedNest",
    VEH + "/Ger_Light/Wespe/Ger_Vehicle_Wespe_RadixiteHowitzer",
]
EXTRA = [
    "/Game/RTS_Survival/Blueprints/Turrets/EmbInfantryTurrets/German/Ger_EIT_Sniper_Kar98",
    "/Game/RTS_Survival/Blueprints/Turrets/EmbInfantryTurrets/German/Ger_EIT_RoofGrenadeLauncher",
    "/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/JagerTrupp/Squad_Ger_JagerTrupp",
]
MAX_VERTICES = 5000


def vec(value):
    return [round(value.x, 2), round(value.y, 2), round(value.z, 2)]


def rot(value):
    return [round(value.roll, 2), round(value.pitch, 2), round(value.yaw, 2)]


def path_of(obj):
    return obj.get_path_name() if obj else None


def safe(obj, key):
    try:
        return obj.get_editor_property(key)
    except Exception:  # noqa: BLE001 - property missing on this class
        return None


def gather_templates(blueprint):
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    entries = []
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
        data = library.get_data(handle)
        template = library.get_object(data)
        if template is None:
            continue
        entry = {"name": str(library.get_variable_name(data)), "class": template.get_class().get_name(),
                 "inherited": bool(library.is_inherited_component(data))}
        try:
            entry["attach_parent"] = str(library.get_variable_name(library.get_data(library.get_parent_handle(data))))
        except Exception:  # noqa: BLE001
            pass
        if isinstance(template, unreal.SceneComponent):
            entry["loc"] = vec(template.get_editor_property("relative_location"))
            entry["rot"] = rot(template.get_editor_property("relative_rotation"))
            entry["scale"] = vec(template.get_editor_property("relative_scale3d"))
            socket = safe(template, "attach_socket_name")
            if socket:
                entry["socket"] = str(socket)
            entry["visible"] = bool(safe(template, "visible"))
        if isinstance(template, unreal.StaticMeshComponent):
            entry["mesh"] = path_of(template.get_editor_property("static_mesh"))
            entry["materials"] = [path_of(m) for m in (safe(template, "override_materials") or [])]
        elif isinstance(template, unreal.SkeletalMeshComponent):
            entry["mesh"] = path_of(safe(template, "skeletal_mesh_asset") or safe(template, "skeletal_mesh"))
            entry["materials"] = [path_of(m) for m in (safe(template, "override_materials") or [])]
            entry["anim_class"] = path_of(safe(template, "anim_class"))
        elif isinstance(template, unreal.ChildActorComponent):
            entry["child_class"] = path_of(template.get_editor_property("child_actor_class"))
        if template.get_class().get_name() == "EmbeddedTurretMountComponent":
            entry["mount_socket"] = str(safe(template, "MountSocketName"))
            entry["mount_mesh"] = str(safe(template, "MountMesh"))
        entries.append(entry)
    return entries


def mesh_info(mesh_path):
    mesh = unreal.load_asset(mesh_path.split(".")[0])
    if not isinstance(mesh, unreal.StaticMesh):
        return {"class": mesh.get_class().get_name() if mesh else None}
    box = mesh.get_bounding_box()
    info = {"bounds": [vec(box.min), vec(box.max)], "sockets": []}
    for socket in mesh.get_sockets_by_tag(""):
        info["sockets"].append({"socket": str(socket.get_editor_property("socket_name")),
                                "loc": vec(socket.get_editor_property("relative_location"))})
    try:
        description = mesh.get_static_mesh_description(0)
        count = description.get_vertex_count()
        step = max(1, count // MAX_VERTICES)
        info["vertex_count"] = count
        info["vertices"] = [vec(description.get_vertex_position(unreal.VertexID(i))) for i in range(0, count, step)]
    except Exception as error:  # noqa: BLE001
        info["vertex_error"] = repr(error)
    return info


def blueprint_info(path, result, meshes):
    blueprint = unreal.load_asset(path.split(".")[0])
    if blueprint is None:
        result["errors"].append(f"missing {path}")
        return []
    generated = unreal.BlueprintEditorLibrary.generated_class(blueprint)
    info = {"parent": path_of(unreal.BlueprintEditorLibrary.get_blueprint_parent_class(blueprint)) if hasattr(
        unreal.BlueprintEditorLibrary, "get_blueprint_parent_class") else None,
            "templates": gather_templates(blueprint)}
    cdo = unreal.get_default_object(generated)
    for key in ("UnitSubtype", "TankSubtype", "SquadUnitsClasses", "SquadUnitClasses"):
        value = safe(cdo, key)
        if value is not None:
            info[key] = [path_of(v) for v in value] if isinstance(value, unreal.Array) else str(value)
    try:
        info["super"] = generated.get_super_class().get_path_name() if hasattr(generated, "get_super_class") else None
    except Exception:  # noqa: BLE001
        pass
    result["blueprints"][path] = info
    children = []
    for entry in info["templates"]:
        if entry.get("mesh") and entry["class"] == "StaticMeshComponent" or entry["class"].endswith(
                "StaticMeshComponent"):
            if entry.get("mesh"):
                meshes.add(entry["mesh"])
        if entry.get("child_class"):
            children.append(entry["child_class"])
    return children


def main():
    os.makedirs(OUT, exist_ok=True)
    result = {"blueprints": {}, "meshes": {}, "errors": []}
    meshes = set()
    turrets = set()
    for path in HOSTS + EXTRA:
        try:
            turrets.update(blueprint_info(path, result, meshes))
        except Exception:  # noqa: BLE001
            result["errors"].append(traceback.format_exc())
    for path in sorted(turrets):
        try:
            blueprint_info(path, result, meshes)
        except Exception:  # noqa: BLE001
            result["errors"].append(traceback.format_exc())
    for mesh in sorted(meshes):
        try:
            result["meshes"][mesh] = mesh_info(mesh)
        except Exception:  # noqa: BLE001
            result["errors"].append(traceback.format_exc())
    with open(f"{OUT}/hosts.json", "w") as handle:
        json.dump(result, handle)
    unreal.log(f"RGG_DUMP done blueprints={len(result['blueprints'])} meshes={len(result['meshes'])} "
               f"errors={len(result['errors'])}")


try:
    main()
finally:
    unreal.SystemLibrary.quit_editor()

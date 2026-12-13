"""Headless dump of the Soviet wall and gate Blueprints: parent class, components, meshes, sockets and bounds.

Run with the DebugGame editor commandlet: -run=pythonscript -script="<this file>" -nullrhi.
Writes Saved/SkirmishAI/Walls/rus_walls_dump.json and logs RTS_RUS_WALL_DUMP lines.
"""
import json
import os

import unreal

FOLDER = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall"
OUT = os.path.join(unreal.Paths.project_saved_dir(), "SkirmishAI", "Walls", "rus_walls_dump.json")
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary


def vec(v):
    return [round(v.x, 1), round(v.y, 1), round(v.z, 1)]


def rot(r):
    return [round(r.pitch, 1), round(r.yaw, 1), round(r.roll, 1)]


def describe_mesh(mesh):
    if mesh is None:
        return None
    bounds = mesh.get_bounding_box()
    sockets = []
    try:
        socket_list = list(mesh.get_editor_property("sockets") or [])
    except Exception:
        socket_list = [mesh.find_socket(name) for name in (mesh.get_socket_names() if hasattr(mesh, "get_socket_names") else [])]
    for name in socket_list:
        if name is None:
            continue
        try:
            sockets.append({"name": str(name.get_editor_property("socket_name")),
                        "loc": vec(name.get_editor_property("relative_location")),
                        "rot": rot(name.get_editor_property("relative_rotation"))})
        except Exception:
            continue
    return {"path": mesh.get_path_name(), "min": vec(bounds.min), "max": vec(bounds.max), "sockets": sockets}


def describe_component(obj):
    entry = {"name": obj.get_name(), "class": obj.get_class().get_name()}
    if isinstance(obj, unreal.SceneComponent):
        entry["loc"] = vec(obj.get_editor_property("relative_location"))
        entry["rot"] = rot(obj.get_editor_property("relative_rotation"))
        entry["scale"] = vec(obj.get_editor_property("relative_scale3d"))
    if isinstance(obj, unreal.StaticMeshComponent):
        entry["mesh"] = describe_mesh(obj.get_editor_property("static_mesh"))
        entry["collision"] = str(obj.get_collision_profile_name())
    if isinstance(obj, unreal.ShapeComponent) and isinstance(obj, unreal.BoxComponent):
        entry["box_extent"] = vec(obj.get_editor_property("box_extent"))
    return entry


def describe_blueprint(path):
    bp = unreal.load_asset(path)
    generated = bp.generated_class()
    cdo = unreal.get_default_object(generated)
    entry = {"asset": path, "is_bxp": isinstance(cdo, unreal.BuildingExpansion), "components": []}
    for prop in ("building_expansion_type", "bxp_type", "m_building_expansion_type", "BuildingExpansionType"):
        try:
            entry["type"] = str(cdo.get_editor_property(prop))
            break
        except Exception:
            continue
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        obj = SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(handle), bp)
        if obj is not None and isinstance(obj, unreal.ActorComponent):
            entry["components"].append(describe_component(obj))
    return entry


def main():
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    assets = registry.get_assets_by_path(FOLDER, recursive=False)
    result = []
    for data in assets:
        if str(data.asset_class_path.asset_name) != "Blueprint":
            continue
        path = str(data.package_name)
        try:
            entry = describe_blueprint(path)
        except Exception as error:
            entry = {"asset": path, "error": str(error)}
        result.append(entry)
        unreal.log("RTS_RUS_WALL_DUMP " + json.dumps(entry))
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w") as handle:
        json.dump(result, handle, indent=1)
    unreal.log("RTS_RUS_WALL_DUMP done {} blueprints -> {}".format(len(result), OUT))


main()

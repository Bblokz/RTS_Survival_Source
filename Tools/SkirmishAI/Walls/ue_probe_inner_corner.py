"""Headless probe before building the inward wall corner: GeometryScript Python names, the straight's sockets and
collision, and gate C's components. Writes Saved/SkirmishAI/Walls/probe_inner_corner.json."""
import json
import os

import unreal

OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "SkirmishAI", "Walls",
                   "probe_inner_corner.json")
STRAIGHT = "/Game/RTS_Survival/Meshes/RustedRefinery/SM_RustedRefinery_WalkableWall"
GATE_C = "/Game/RTS_Survival/Blueprints/Buildings/Walls/RusWalls/Gates/BP_RusWallGateC"


def names(prefix):
    return sorted(n for n in dir(unreal) if n.startswith(prefix))


def methods(cls_name):
    cls = getattr(unreal, cls_name, None)
    return sorted(m for m in dir(cls) if not m.startswith("_")) if cls else None


def main():
    info = {"geometry_script_classes": names("GeometryScript")}
    for cls_name in info["geometry_script_classes"]:
        if "Functions" in cls_name or "Utils" in cls_name or "Library" in cls_name:
            info.setdefault("methods", {})[cls_name] = methods(cls_name)
    mesh = unreal.load_asset(STRAIGHT)
    try:
        sockets = mesh.get_sockets_by_tag("")
        info["straight_sockets"] = [
            {"name": str(s.socket_name), "loc": [s.relative_location.x, s.relative_location.y, s.relative_location.z],
             "rot": [s.relative_rotation.pitch, s.relative_rotation.yaw, s.relative_rotation.roll]}
            for s in sockets]
    except Exception as error:  # noqa: BLE001
        info["straight_sockets_error"] = str(error)
    info["straight_materials"] = [str(m.get_editor_property("material_slot_name")) for m in mesh.get_editor_property("static_materials")]
    body = mesh.get_editor_property("body_setup")
    try:
        geom = body.get_editor_property("agg_geom")
        info["straight_convex"] = len(geom.get_editor_property("convex_elems"))
        info["straight_boxes"] = len(geom.get_editor_property("box_elems"))
    except Exception as error:  # noqa: BLE001
        info["straight_collision_error"] = str(error)
    try:
        info["dynamic_mesh"] = str(unreal.new_object(unreal.DynamicMesh))
    except Exception as error:  # noqa: BLE001
        info["dynamic_mesh_error"] = str(error)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    bp = unreal.load_asset(GATE_C)
    comps = []
    for handle in sds.k2_gather_subobject_data_for_blueprint(bp):
        obj = lib.get_object_for_blueprint(sds.k2_find_subobject_data_from_handle(handle), bp)
        if obj is None:
            continue
        entry = {"name": obj.get_name(), "class": obj.get_class().get_name()}
        if isinstance(obj, unreal.StaticMeshComponent):
            sm = obj.get_editor_property("static_mesh")
            entry["mesh"] = sm.get_path_name() if sm else None
            if sm:
                box = sm.get_bounding_box()
                entry["bounds"] = [[box.min.x, box.min.y, box.min.z], [box.max.x, box.max.y, box.max.z]]
                entry["materials"] = [m.get_path_name() if m else None for m in obj.get_materials()]
        if isinstance(obj, unreal.SceneComponent):
            loc = obj.get_editor_property("relative_location")
            entry["loc"] = [loc.x, loc.y, loc.z]
        comps.append(entry)
    info["gate_c"] = comps
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w") as handle:
        json.dump(info, handle, indent=1)
    unreal.log("RTS_INNER_CORNER_PROBE written " + OUT)


main()

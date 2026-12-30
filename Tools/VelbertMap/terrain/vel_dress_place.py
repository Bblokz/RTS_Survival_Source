"""Puts gen/dress.json (vel_dress_gen.py) into the open map. Labels: ROAD_ edging, guard stones, heaps; HILL_ blocks and scree; EDGE_ growth past the play border; DECAL_ marks; RES_ resource fields.
Repeated things are instanced, in four parts of the map so that far parts drop out. Only the blocks (Block_A, Block_B) have collision and shape the navmesh."""
import json

import unreal

import vel_common as pc

KUV = "/Game/RTS_Survival/Blueprints/Environment/Kursk/Vegetation/"


def _group(label, folder, mesh_path, at, material=None, shadow=True, cull=0, solid=False):
    mesh = unreal.load_asset(mesh_path)
    if mesh is None:
        pc.MISSING.add(mesh_path)
        return 0
    actor = pc.instance_actor(label, folder, mesh, at, collision=solid, material=material)
    comp = actor.get_component_by_class(unreal.HierarchicalInstancedStaticMeshComponent)
    comp.set_editor_property("cast_shadow", shadow)
    if not solid:
        comp.set_editor_property("affect_distance_field_lighting", False)
        comp.set_editor_property("affect_dynamic_indirect_lighting", False)
    if cull:
        comp.set_editor_property("instance_end_cull_distance", cull)
        comp.set_editor_property("instance_start_cull_distance", int(cull * 0.8))
    return len(at)


def run():
    pc.require_map()
    with open(pc.GEN + "dress.json") as handle:
        data = json.load(handle)
    for prefix in ("ROAD_", "HILL_", "EDGE_", "DECAL_", "RES_", "PLANT_", "WAY_", "SCRAP_"):
        pc.clear_prefix(prefix)
    part = lambda x, y: int(x > 0) * 2 + int(y > 0)
    groups, n = {}, 0
    for name, x, y, z, yaw, pitch, roll, s in data["stones"]:
        groups.setdefault((name, part(x, y)), []).append(pc.transform(x, y, z, yaw, pitch, roll, s))
    for (name, k), at in sorted(groups.items()):
        hill = name.startswith(("Block", "Scree"))
        n += _group("%s_%s_%d" % ("HILL" if hill else "ROAD", name, k), pc.FOLDER + ("Hills" if hill else "Roads"), pc.ASSETS + "/Meshes/SM_VEL_" + name, at, solid=name.startswith("Block"), cull=0 if hill else 16000)
    pc.make_instance("MI_VEL_Growth", KUV + "Materials/MI_KU_Vegetation", {}, {"TintA": (0.52, 0.46, 0.36, 1.0), "TintB": (0.72, 0.62, 0.46, 1.0)})      # burnt summer: Kursk's greens glow at night
    dull, groups, g = unreal.load_asset(pc.ASSETS + "/MI_VEL_Growth"), {}, 0
    for name, x, y, z, yaw, s in data["growth"]:
        groups.setdefault((name, part(x, y)), []).append(pc.transform(x, y, z, yaw, scale=s))
    for (name, k), at in sorted(groups.items()):
        g += _group("EDGE_%s_%d" % (name, k), pc.FOLDER + "PastTheBorder", KUV + "Meshes/SM_KUV_" + name, at, dull, shadow=name.startswith("Blackthorn"), cull=15000)
    groups, p = {}, 0
    for name, x, y, z, yaw, s in data.get("plants", []):
        groups.setdefault((name, int((x + 30000) // 20001) * 3 + int((y + 37500) // 25001)), []).append(pc.transform(x, y, z, yaw, scale=s))
    for (name, k), at in sorted(groups.items()):
        path = pc.ASSETS.rsplit("/", 1)[0] + "/Heath/Meshes/SM_VEL_Veg_" + name
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            p += _group("PLANT_%s_%d" % (name, k), pc.FOLDER + "Plants", path, at, shadow=False, cull=15000)
    mats = {}
    for i, e in enumerate(data["decals"]):
        mat = mats.setdefault(e["mat"], unreal.load_asset(e["mat"]))
        if mat is None:
            pc.MISSING.add(e["mat"])
            continue
        actor = pc.spawn(unreal.DecalActor, e["x"], e["y"], e["z"] + 20.0, 0.0, "DECAL_track_%04d" % i, pc.FOLDER + "Marks")
        actor.set_actor_rotation(pc.rot(e["yaw"] + 90.0, -90.0), False)
        actor.decal.set_decal_material(mat)
        actor.decal.set_editor_property("decal_size", unreal.Vector(160.0, e["long"] / 2.0, e["wide"] / 2.0))
        actor.decal.set_fade_screen_size(0.006)
    placed, dulled = 0, 0
    for e in data["resources"]:
        cls = unreal.EditorAssetLibrary.load_blueprint_class(e["bp"]) if unreal.EditorAssetLibrary.does_asset_exist(e["bp"]) else None
        if cls is None:
            pc.MISSING.add(e["bp"])
            continue
        actor = pc.spawn(cls, e["x"], e["y"], e["z"], e["yaw"], e["label"], pc.FOLDER + "Resources")
        if "Metal" in e["bp"]:                                      # the shared scrap mirrors the moon: dull copies, on these actors only
            import vel_scrap_material
            dulled += vel_scrap_material.dull(actor)
        placed += 1
    things = 0
    for e in data.get("things", []):
        if not unreal.EditorAssetLibrary.does_asset_exist(e["path"]):
            pc.MISSING.add(e["path"])
            continue
        blueprint = "/BP_" in e["path"]
        actor = pc.spawn(unreal.EditorAssetLibrary.load_blueprint_class(e["path"]) if blueprint else unreal.StaticMeshActor, e["x"], e["y"], e["z"], 0.0, e["label"], pc.FOLDER + "BesideTheWays", max(e["scale"], 0.01))
        actor.set_actor_rotation(pc.rot(e["yaw"], e["pitch"], e["roll"]), False)
        if not blueprint:
            comp = actor.static_mesh_component
            comp.set_static_mesh(unreal.load_asset(e["path"]))
            comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            if e["scale"] < 0.0:                                                                # wanted size of the longest side (cm); its middle stands on the point, its lowest side at z
                box = comp.static_mesh.get_bounding_box()
                size = [box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z]
                k = -e["scale"] / max(size)
                actor.set_actor_scale3d(unreal.Vector(k, k, k))
                pc.log("dress: %s is %s cm, scale %.2f" % (e["label"], [round(q) for q in size], k))
                mid = unreal.MathLibrary.greater_greater_vector_rotator(unreal.Vector(0.5 * (box.min.x + box.max.x) * k, 0.5 * (box.min.y + box.max.y) * k, 0.0), pc.rot(e["yaw"], e["pitch"], e["roll"]))
                actor.set_actor_location(unreal.Vector(e["x"] - mid.x, e["y"] - mid.y, e["z"] - box.min.z * k), False, False)
            if e.get("material"):                                                               # the heap's own rust (round 8: the shared one is nearly black at night)
                for k in range(comp.get_num_materials()):
                    comp.set_material(k, unreal.load_asset(e["material"]))
            comp.set_editor_property("can_ever_affect_navigation", False)
        things += 1
    pc.log("dress: old things %d of %d" % (things, len(data.get("things", []))))
    pc.log("dress: plants %d of %d; stones %d, growth %d, marks %d, resources %d, dull scrap slots %d" % (p, len(data.get("plants", [])), n, g, len(data["decals"]), placed, dulled))

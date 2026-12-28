"""Read only (run_py.sh): every wheeled chassis and the bodywork of each vehicle on it, for work without the editor.
Saved/WheelFleet/facts/<chassis mesh>.json, Body_<vehicle>.json (all static parts, in chassis mesh space) and fleet.json."""
import json
import unreal
OUT = "D:/UE5Projects/RTS_Survival/Saved/WheelFleet/facts/"
NAMES = """SK_Puma_Wheels SK_Ger_Opel SK_Zil_Chasis SK_Ba11_Wheels SK_Animated_Sdkfz_231 SK_BM13_Chasis SK_GAZMM_Chasis SK_SovietTanker_Chasis
SK_Wheels_Keubel_Chasis SK_Sdkfz221_Wheels SK_BTR152A_Chasis SK_ZIS5V_Chasis SK_BT7_Runner_Wheels""".split()
Q, W, A = unreal.GeometryScript_MeshQueries, unreal.GeometryScript_BoneWeights, unreal.GeometryScript_AssetUtils
first = lambda r: r[0] if isinstance(r, tuple) else r
short = lambda p: p.rsplit("/", 1)[-1].split(".")[0]
xyz = lambda p: [round(p.x, 2), round(p.y, 2), round(p.z, 2)]
inventory = json.load(open("D:/UE5Projects/RTS_Survival/Saved/TrackFleet/inventory.json"))
fleet = {}


def geometry(asset, skeletal):
    mesh = unreal.DynamicMesh()
    copy = A.copy_mesh_from_skeletal_mesh if skeletal else A.copy_mesh_from_static_mesh
    copy(asset, mesh, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
    unreal.GeometryScript_MeshRepair.compact_mesh(mesh)
    points = [first(Q.get_vertex_position(mesh, i)) for i in range(Q.get_num_vertex_i_ds(mesh))]
    tris = [first(Q.get_triangle_indices(mesh, i)) for i in range(Q.get_num_triangle_i_ds(mesh))]
    return mesh, points, [[t.x, t.y, t.z] for t in tris]


for path in inventory["meshes"]:
    if short(path) not in NAMES:
        continue
    asset = unreal.load_asset(path)
    mesh, points, tris = geometry(asset, True)
    bone = [next(x.bone_index for x in W.get_largest_vertex_bone_weight(mesh, i) if isinstance(x, unreal.GeometryScriptBoneWeight)) for i in range(len(points))]
    modifier = unreal.SkeletonModifier(); modifier.set_skeletal_mesh(asset)
    names = [str(b) for b in modifier.get_all_bone_names()]
    at = {n: modifier.get_bone_transform(n, True) for n in names}
    out = {"points": [xyz(p) for p in points], "bone": bone, "tris": tris, "bone_names": names,
           "bones": {n: {"at": xyz(t.translation), "scale": xyz(t.scale3d), "parent": str(modifier.get_parent_name(n))} for n, t in at.items()},
           "bodies": inventory["meshes"][path]["bodies"], "slots": inventory["meshes"][path]["slots"]}
    json.dump(out, open(OUT + short(path) + ".json", "w"))
    fleet[short(path)] = {"mesh": path, "users": []}
    print("ZZ chassis", short(path), len(points), len(tris), names)

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
cache = {}
for vehicle, info in inventory["vehicles"].items():
    part = next((c for c in info["components"] if c.get("mesh") and short(c["mesh"]) in fleet), None)
    if part is None:
        continue
    row = {"blueprint": vehicle, "component": part["name"], "scale": part["scale"], "anim": part["anim"], "parts": []}
    fleet[short(part["mesh"])]["users"].append(row)
    actor = None
    try:
        actor = actors.spawn_actor_from_class(unreal.load_asset(vehicle).generated_class(), unreal.Vector(0, 0, 100000))
        chassis = next(c for c in actor.get_components_by_class(unreal.SkeletalMeshComponent) if c.get_name() == part["name"])
        base = chassis.get_world_transform()
        anim = chassis.get_editor_property("anim_class")
        row["wheeled_anim"] = bool(anim and unreal.MathLibrary.class_is_child_of(anim, unreal.WheeledAnimationInstance))
        body = {"points": [], "tris": [], "part": []}
        for c in actor.get_components_by_class(unreal.StaticMeshComponent):
            mesh = c.get_editor_property("static_mesh")
            if mesh is None or not c.get_editor_property("visible") or c.get_editor_property("hidden_in_game"):
                continue
            if mesh.get_path_name() not in cache:
                cache[mesh.get_path_name()] = geometry(mesh, False)[1:]
            points, tris = cache[mesh.get_path_name()]
            place, start = c.get_world_transform().make_relative(base), len(body["points"])
            row["parts"].append([c.get_name(), mesh.get_name(), len(tris), xyz(place.translation), type(c).__name__])
            if len(tris) > 60000:
                continue
            body["points"] += [xyz(place.transform_location(p)) for p in points]
            body["part"] += [len(row["parts"]) - 1] * len(tris)
            body["tris"] += [[a + start for a in t] for t in tris]
        json.dump(body, open(OUT + "Body_" + short(vehicle) + ".json", "w"))
        print("ZZ body", short(vehicle), len(row["parts"]), "parts", len(body["tris"]), "tris wheeled_anim", row["wheeled_anim"], "scale", part["scale"][0])
    except Exception as error:
        row["error"] = str(error)
        print("ZZ FAILED", short(vehicle), str(error)[:200])
    finally:
        if actor:
            actors.destroy_actor(actor)
json.dump(fleet, open(OUT + "fleet.json", "w"), indent=1)
print("ZZ done")

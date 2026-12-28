"""Puts real track links into the chassis meshes of the gears named in the environment variable TRACK_GEARS (build.sh sets it), in the assets themselves:
bones, 3 detail levels, running gear data, collision spheres off the ground. Run it headless through ../RunningGear/run_py.sh.
Safe to run again: the wheels always come from the untouched copy in Saved/TrackFleet/backup (see backup.py)."""
import json
import math
import time
import os
import sys
import unreal

ROOT = "D:/UE5Projects/RTS_Survival/"
sys.path.insert(0, ROOT + "Source/Tools/TrackFleet")
import gear_path
import placeholders

EAL, QUERIES = unreal.EditorAssetLibrary, unreal.GeometryScript_MeshQueries
MESHES, WEIGHTS = unreal.GeometryScript_MeshEdits, unreal.GeometryScript_BoneWeights
SCREEN_SIZES, BAND_STRIDE = (1.0, 0.22, 0.09), 4
SIDES = (("left", "T_L", -1), ("right", "T_R", 1))
OLD = "/Game/RTS_Survival/_TrackFleetOld/"     # untouched copies of the old meshes, only on this PC


def say(*parts):
    print("ZZ", *parts)


def only(result, kind):
    return next(x for x in (result if isinstance(result, tuple) else (result,)) if isinstance(x, kind))


# ---------------------------------------------------------------------------------------------- old mesh
def load_old(path):
    mesh = unreal.DynamicMesh()
    unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(
        unreal.load_asset(path), mesh, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
    return mesh


def first(result):
    return result[0] if isinstance(result, tuple) else result


def as_lists(mesh):
    """Points, triangle numbers, triangles, texture places and material numbers of a mesh without holes in its numbering."""
    points = [(p.x, p.y, p.z) for p in (first(QUERIES.get_vertex_position(mesh, i)) for i in range(QUERIES.get_num_vertex_i_ds(mesh)))]
    ids, tris, uvs, mats = list(range(QUERIES.get_num_triangle_i_ds(mesh))), [], [], []
    for t in ids:
        corner = first(QUERIES.get_triangle_indices(mesh, t))
        tris.append((corner.x, corner.y, corner.z))
        uvs.append([(q.x, q.y) for q in QUERIES.get_triangle_u_vs(mesh, 0, t) if isinstance(q, unreal.Vector2D)])
        mats.append(first(unreal.GeometryScript_Materials.get_triangle_material_id(mesh, t)))
    return points, ids, tris, uvs, mats


def wheels(path, spec, triangles):
    """The old mesh without its belts and without the engine's placeholder, material numbers equal to the slots."""
    mesh = load_old(path)
    unreal.GeometryScript_MeshRepair.compact_mesh(mesh)
    points, ids, tris, uvs, mats = as_lists(mesh)
    drop, slot_of = placeholders.find(points, tris, uvs, mats)
    belt = set(spec["track_slots"].values())
    axle_bones = {a[s] for a in spec["axles"] for s in ("left", "right")} | set(spec.get("free_bones", []))
    names = [str(n.get_editor_property("name")) for n in bone_names(mesh)]
    gone, keep_in_belt_slot = [], 0
    for number, (t, tri, mat) in enumerate(zip(ids, tris, mats)):
        if number in drop:
            gone.append(t)
            continue
        if slot_of[mat] in belt:
            if names[main_bone(mesh, tri[0])] in axle_bones:
                keep_in_belt_slot += 1
            else:
                gone.append(t)
                continue
        if slot_of[mat] != mat:
            unreal.GeometryScript_Materials.set_triangle_material_id(mesh, t, slot_of[mat])
    MESHES.delete_triangles_from_mesh(mesh, unreal.GeometryScript_List.convert_array_to_index_list(gone, unreal.GeometryScriptIndexType.TRIANGLE))
    # A mesh with a hull in it needs more than one that only has wheels.
    triangles = max(triangles[0], int(mesh.get_triangle_count() * triangles[1])) if triangles else 0
    if triangles and mesh.get_triangle_count() > triangles:
        unreal.GeometryScript_MeshSimplification.apply_simplify_to_triangle_count(mesh, triangles, unreal.GeometryScriptSimplifyMeshOptions())
    unreal.GeometryScript_MeshRepair.compact_mesh(mesh)
    say("  wheels", mesh.get_triangle_count(), "removed", len(gone), "wheel triangles in a track slot", keep_in_belt_slot)
    return mesh


def bone_names(mesh):
    return only(WEIGHTS.get_all_bones_info(mesh), unreal.Array)


def main_bone(mesh, vertex):
    weight = only(WEIGHTS.get_largest_vertex_bone_weight(mesh, vertex), unreal.GeometryScriptBoneWeight)
    return weight.get_editor_property("bone_index")


# ---------------------------------------------------------------------------------------------- bones
def link_transform(link, side_y):
    x, z, dir_x, dir_z = link
    angle = math.atan2(-dir_z, dir_x)
    return unreal.Transform(unreal.Vector(x, side_y, z), unreal.Quat(0, math.sin(angle / 2), 0, math.cos(angle / 2)).rotator())


def add_bones(mesh, spec, rest):
    modifier = unreal.SkeletonModifier()
    if not modifier.set_skeletal_mesh(mesh):
        raise RuntimeError("cannot edit the bones")
    have = [str(n) for n in modifier.get_all_bone_names()]
    root = have[0]
    root_at = modifier.get_bone_transform(root, True)
    fresh, places, moved, moved_to = [], [], [], []
    for side, prefix, _ in SIDES:
        for number, link in enumerate(rest[side], 1):
            name, at = "%s%d" % (prefix, number), link_transform(link, spec["track_y"][side])
            if name in have:
                moved.append(name)
                moved_to.append(at)
            else:
                fresh.append(name)
                places.append(at.make_relative(root_at))
    if moved:
        modifier.set_bones_transforms(moved, [m.make_relative(root_at) for m in moved_to], False)
    if fresh and not modifier.add_bones(fresh, [root] * len(fresh), places):
        raise RuntimeError("cannot add the bones")
    say("  bones: had", len(have), "new", len(fresh), "moved", len(moved), "commit", modifier.commit_skeleton_to_skeletal_mesh())
    modifier = unreal.SkeletonModifier()
    modifier.set_skeletal_mesh(mesh)
    check = modifier.get_bone_transform("T_R10", True).translation
    want = rest["right"][9]
    if abs(check.x - want[0]) + abs(check.z - want[1]) > 0.1:
        raise RuntimeError("T_R10 is at %s, wanted %s" % (check, want))
    return [str(n) for n in modifier.get_all_bone_names()]


# ---------------------------------------------------------------------------------------------- links
class Buffers:
    def __init__(self):
        self.v, self.n, self.uv, self.t, self.bone = [], [], [], [], []


def place(link, side_y, p):
    x, z, dx, dz = link
    return x + p[0] * dx - p[2] * dz, side_y + p[1], z + p[0] * dz + p[2] * dx


def turn(link, n):
    return n[0] * link[2] - n[2] * link[3], n[1], n[0] * link[3] + n[2] * link[2]


def full_links(shapes, links, side_y, mirror):
    """A modelled link once per bone, two shapes take turns; +Y of the link is the outer side, so the left track gets it mirrored."""
    b = Buffers()
    for i, link in enumerate(links):
        base, shape = len(b.v), shapes[i % len(shapes)]
        b.v += [place(link, side_y, (p[0], p[1] * mirror, p[2])) for p in shape["points"]]
        b.n += [turn(link, (n[0], n[1] * mirror, n[2])) for n in shape["normals"]]
        b.uv += shape["uvs"]
        b.bone += [i] * len(shape["points"])
        b.t += [(base + t[0], base + t[1], base + t[2]) if mirror > 0 else (base + t[0], base + t[2], base + t[1]) for t in shape["triangles"]]
    return b


def quad(b, corners, normal, uvs, bones):
    base = len(b.v)
    b.v += corners
    b.n += [normal] * 4
    b.uv += uvs
    b.bone += bones
    b.t += [(base, base + 1, base + 2), (base, base + 2, base + 3)]


def belt(spec, links, pitch, side_y, stride):
    """stride 1: a plain plate per link. stride n: one closed belt that bends only at every nth link."""
    b, h, w, k = Buffers(), pitch / 2, spec["half_width"], spec["track_thickness"] / 2
    far = spec["far_uv"]
    knots = list(range(0, len(links), stride))
    for number, i in enumerate(knots):
        j = knots[(number + 1) % len(knots)] if stride > 1 else i
        near_x, far_x = -h, (-h if stride > 1 else h)
        rim = lambda q, x, y, z: place(links[q], side_y, (x, y, z))
        for (ya, za), (yb, zb), n, area in (((-w, k), (w, k), (0, 0, 1), far["outer"]), ((w, -k), (-w, -k), (0, 0, -1), far["inner"]),
                                            ((w, k), (w, -k), (0, 1, 0), far.get("edge", far["outer"])), ((-w, -k), (-w, k), (0, -1, 0), far.get("edge", far["outer"]))):
            across0, across1, along0, along1 = area      # texture place across the track and, for one link, along it
            along1 = along0 + (along1 - along0) * stride
            uvs = [(across0, along0), (across0, along1), (across1, along1), (across1, along0)]
            if far.get("along", "v") == "u":
                uvs = [(q[1], q[0]) for q in uvs]
            quad(b, [rim(i, near_x, ya, za), rim(j, far_x, ya, za), rim(j, far_x, yb, zb), rim(i, near_x, yb, zb)], turn(links[i], n), uvs, [i, j, j, i])
    return b


def append(mesh, b, slot, first_bone, bone_index):
    """The engine wants triangles clockwise seen from outside, the buffers have them the other way."""
    buffers = unreal.GeometryScriptSimpleMeshBuffers()
    buffers.vertices = [unreal.Vector(*p) for p in b.v]
    buffers.normals = [unreal.Vector(*p) for p in b.n]
    buffers.uv0 = [unreal.Vector2D(*p) for p in b.uv]
    buffers.triangles = [unreal.IntVector(t[0], t[2], t[1]) for t in b.t]
    first = QUERIES.get_num_vertex_i_ds(mesh)
    MESHES.append_buffers_to_mesh(mesh, buffers, slot)
    for index, bone in enumerate(b.bone):
        weight = unreal.GeometryScriptBoneWeight()
        weight.bone_index, weight.weight = bone_index["%s%d" % (first_bone, bone + 1)], 1.0
        WEIGHTS.set_vertex_bone_weights(mesh, first + index, [weight])


# ---------------------------------------------------------------------------------------------- physics
def save(asset):
    """Another editor that looks at the file keeps it from being written for a moment."""
    for _ in range(6):
        if EAL.save_loaded_asset(asset, False):
            return
        time.sleep(5)
    raise RuntimeError("could not save " + asset.get_path_name())


def lift_collision(mesh, spec, old_physics):
    """Every shape of the hull body keeps its size and goes up until its lowest point has room for the wheels to spring in."""
    physics = mesh.get_editor_property("physics_asset")
    modifier = unreal.SkeletonModifier()
    modifier.set_skeletal_mesh(mesh)
    ground = min(p[1] for side in ("left", "right") for p in gear_path.loop(gear_path.circles(spec, side), 0)) - spec["track_thickness"] / 2
    wanted = ground + spec["max_compression"] + 9.0
    inventory = json.load(open(ROOT + "Saved/TrackFleet/inventory.json"))["meshes"]
    bones = {name: bone["at"] for name, bone in inventory[spec["meshes"][0]]["bones"].items()}
    for setup in bodies(physics):
        bone = str(setup.get_editor_property("bone_name"))
        if bone not in bones:      # a body for a bone the mesh lacks does nothing in the game
            say("  body", bone, "has no bone")
            continue
        old = next(s for s in bodies(old_physics) if str(s.get_editor_property("bone_name")) == bone)
        source, geometry = old.get_editor_property("agg_geom"), setup.get_editor_property("agg_geom").copy()
        place = modifier.get_bone_transform(bone, True)
        base, text, scale = bones[bone][2], [], place.scale3d.z     # some root bones are scaled, and their shapes with them
        if abs(place.rotation.rotator().roll) + abs(place.rotation.rotator().pitch) + abs(place.rotation.rotator().yaw) > 0.5:
            raise RuntimeError("the hull body of %s is turned: %s" % (bone, place.rotation.rotator()))
        for kind, half_height in (("sphere_elems", lambda e: e.get_editor_property("radius")),
                                  ("box_elems", lambda e: e.get_editor_property("z") / 2),
                                  ("sphyl_elems", lambda e: e.get_editor_property("radius") + abs(e.get_editor_property("length")) / 2)):
            elements = []
            for number in range(len(source.get_editor_property(kind))):
                element = source.get_editor_property(kind)[number].copy()
                centre = element.get_editor_property("center")
                up = max(0.0, wanted - (base + (centre.z - half_height(element)) * scale))
                element.set_editor_property("center", unreal.Vector(centre.x, centre.y, centre.z + up / scale))
                elements.append(element)
                text.append("%s +%.0f" % (kind[:3], up))
            geometry.set_editor_property(kind, elements)
        if len(source.get_editor_property("convex_elems")):
            text.append("CONVEX %d not lifted" % len(source.get_editor_property("convex_elems")))
        setup.set_editor_property("agg_geom", geometry)
        say("  body", bone, "ground", round(ground, 1), text)
    save(physics)


def bodies(physics):
    found = []
    for number in range(0, 120):
        for name in ("SkeletalBodySetup_%d" % number, "BodySetup_%d" % number):
            body = unreal.find_object(None, physics.get_path_name() + ":" + name) or unreal.load_object(None, physics.get_path_name() + ":" + name)
            if body:
                found.append(body)
    return found


# ---------------------------------------------------------------------------------------------- data
def set_data(mesh, spec):
    roles = {"Road": unreal.TrackAxleRole.ROAD, "End": unreal.TrackAxleRole.END, "Steered": unreal.TrackAxleRole.STEERED,
             "ReturnRoller": unreal.TrackAxleRole.RETURN_ROLLER}
    axles = []
    for a in spec["axles"]:
        axle = unreal.TrackAxle()
        for name, value in (("left_bone", a["left"]), ("right_bone", a["right"]), ("role", roles[a["role"]]), ("radius", a["radius"])):
            axle.set_editor_property(name, value)
        axles.append(axle)
    layout = unreal.TrackRunningGearLayout()
    layout.set_editor_property("axles", axles)
    for name in ("links_per_side", "track_thickness", "max_compression", "max_droop", "upper_run_sag"):
        layout.set_editor_property(name, spec[name])
    others = [d for d in mesh.get_editor_property("asset_user_data") if d and not isinstance(d, unreal.TrackRunningGearData)]
    data = unreal.new_object(unreal.TrackRunningGearData, mesh)
    data.set_editor_property("layout", layout)
    if spec.get("track_material"):
        data.set_editor_property("track_material", unreal.load_asset(spec["track_material"]))
    mesh.set_editor_property("asset_user_data", others + [data])


def set_detail_levels(mesh, spec):
    infos = mesh.get_editor_property("lod_info")
    for level, info in enumerate(infos):
        info.set_editor_property("screen_size", unreal.PerPlatformFloat(SCREEN_SIZES[level]))
        if level == 2:
            unused = []
            for _, prefix, _ in SIDES:
                for i in range(spec["links_per_side"]):
                    if i % BAND_STRIDE:
                        bone = unreal.BoneReference()
                        bone.set_editor_property("bone_name", "%s%d" % (prefix, i + 1))
                        unused.append(bone)
            info.set_editor_property("bones_to_remove", unused)
        infos[level] = info
    mesh.set_editor_property("lod_info", infos)


def build(gear, spec, path):
    name = path.split("/")[-1]
    say(gear, name)
    mesh = unreal.load_asset(path)
    slots = [str(s.get_editor_property("material_slot_name")) for s in mesh.get_editor_property("materials")]
    rest, pitch = {}, {}
    for side, _, _ in SIDES:
        rest[side], pitch[side] = gear_path.rest(spec, side)
    names = add_bones(mesh, spec, rest)
    shapes = gear_path.link_shapes(gear, spec)
    with_bones = load_old(path)
    for level, wheel_triangles in enumerate((None, (3000, 0.4), (900, 0.12))):
        part = wheels(OLD + name, spec, wheel_triangles)
        # The old wheels keep their weights; the bones they lack come from the mesh that has the link bones now.
        options = unreal.GeometryScriptCopyBonesFromMeshOptions()
        options.set_editor_property("reindex_weights", True)
        WEIGHTS.copy_bones_from_mesh(with_bones, part, options)
        index = {str(n.get_editor_property("name")): i for i, n in enumerate(bone_names(part))}
        for side, prefix, mirror in SIDES:
            at = (rest[side], spec["track_y"][side])
            b = (full_links(shapes, *at, mirror) if level == 0 else belt(spec, at[0], pitch[side], at[1], 1 if level == 1 else BAND_STRIDE))
            append(part, b, spec["track_slots"][side], prefix, index)
        options = unreal.GeometryScriptCopyMeshToAssetOptions()
        options.set_editor_property("enable_recompute_normals", False)
        options.set_editor_property("enable_recompute_tangents", True)
        options.set_editor_property("replace_materials", False)
        options.set_editor_property("emit_transaction", True)   # the engine insists on one
        lod = unreal.GeometryScriptMeshWriteLOD()
        lod.set_editor_property("lod_index", level)
        result = unreal.GeometryScript_AssetUtils.copy_mesh_to_skeletal_mesh(part, mesh, options, lod)
        say("  level", level, "triangles", part.get_triangle_count(), only(result, unreal.GeometryScriptOutcomePins))
    set_detail_levels(mesh, spec)
    set_data(mesh, spec)
    lift_collision(mesh, spec, unreal.load_asset(OLD + name).get_editor_property("physics_asset"))
    after = [str(s.get_editor_property("material_slot_name")) for s in mesh.get_editor_property("materials")]
    bounds = mesh.get_bounds()
    say("  slots", after, "same" if after == slots else "CHANGED", "bones", len(names), "bounds", [round(v) for v in (bounds.box_extent.x, bounds.box_extent.y, bounds.box_extent.z)])
    save(mesh.get_editor_property("skeleton"))
    save(mesh)


for wanted in os.environ["TRACK_GEARS"].split():
    gear_spec = gear_path.load(wanted)
    for mesh_path in gear_spec["meshes"]:
        try:
            build(wanted, gear_spec, mesh_path)
            say("BUILT", wanted, mesh_path)
        except Exception as error:
            import traceback
            say("FAILED", wanted, mesh_path, repr(error), traceback.format_exc().replace("\n", " / "))
say("done")

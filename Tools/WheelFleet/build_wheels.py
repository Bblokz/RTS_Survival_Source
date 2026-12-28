"""Unreal editor Python. Build or verify the three isolated sprung-wheel assets."""
import argparse
import json
import math
import os
from pathlib import Path
import time


HERE = Path(__file__).resolve().parent
LAYOUT_FIELDS = ("links_per_side", "track_thickness", "upper_run_sag",
                 "max_compression", "max_droop", "max_steer_angle")
TUNING_FIELDS = ("damping_rate", "bump_stop_stiffness_scale", "max_wheel_load_scale", "parked_friction",
                 "drive_height_factor", "retrace_distance", "retrace_seconds")
OTHER_SHAPES = ("box_elems", "sphyl_elems", "convex_elems", "tapered_capsule_elems",
                "level_set_elems", "skinned_level_set_elems")
CLEARANCE_MARGIN = 9.0
READBACK_TOLERANCE = 0.00001


def say(*parts):
    print("ZZ", *parts, flush=True)


def load_spec(gear):
    spec = json.loads((HERE / "gears" / gear / "gear.json").read_text(encoding="utf-8"))
    in_place = "bodies" in spec
    if len(spec["meshes"]) != 1 or spec["links_per_side"] != 0 or spec["track_thickness"] != 0:
        raise ValueError("a wheeled gear needs one chassis mesh, zero links and zero track thickness")
    if not in_place:
        if not spec["output_folder"].startswith("/Game/") or not spec["output_folder"].endswith("/SprungWheels"):
            raise ValueError("the output folder must be a SprungWheels folder in /Game")
        if not spec["mesh_name"].startswith("SK_") or "/" in spec["mesh_name"]:
            raise ValueError("mesh_name must be a single SK_ asset name")
    if not 0 <= spec["max_steer_angle"] < math.pi / 2:
        raise ValueError("steering lock must be in radians, in [0, pi/2)")
    for field in LAYOUT_FIELDS + ("ground_z",):
        if not math.isfinite(spec[field]):
            raise ValueError(f"{field} must be finite")
    if min(spec["max_compression"], spec["max_droop"]) < 0:
        raise ValueError("suspension travel must be non-negative")
    if len(spec["axles"]) < 2:
        raise ValueError("a wheeled gear needs at least two axles")
    bones = set()
    previous = (-1, 0)
    for axle in spec["axles"]:
        if axle["role"] not in ("Road", "Steered") or not math.isfinite(axle["radius"]) or axle["radius"] <= 0:
            raise ValueError(f"invalid wheeled axle {axle}")
        left, right = (axle[side + "_centre"] for side in ("left", "right"))
        order = (int(axle["role"] == "Steered"), -(left[0] + right[0]) / 2)
        if order <= previous or left[1] >= 0 or right[1] <= 0:
            raise ValueError("use left (-Y) and right (+Y), Road then Steered, front to rear in each group")
        previous = order
        for side in ("left", "right"):
            bone, centre = axle[side], axle[side + "_centre"]
            if bone in bones or len(centre) != 3 or not all(math.isfinite(value) for value in centre):
                raise ValueError(f"invalid or repeated wheel {bone}")
            if abs(centre[2] - axle["radius"] - spec["ground_z"]) > (1.5 if in_place else 0.02):
                raise ValueError(f"{bone} does not meet the specified rest ground plane")
            bones.add(bone)
    if set(spec["tuning"]) != set(TUNING_FIELDS) or not all(math.isfinite(v) for v in spec["tuning"].values()):
        raise ValueError("specify each suspension tuning property as a finite number")
    return spec


def asset_paths(spec):
    folder, mesh = spec["output_folder"], spec["mesh_name"]
    return folder + "/" + mesh, folder + "/" + mesh + "_Skeleton", folder + "/Phy_" + mesh[3:]


def object_path(asset):
    return asset.get_path_name() if asset is not None else None


def tag_path(unreal, path, tag):
    raw = unreal.EditorAssetLibrary.find_asset_data(path).get_tag_value(tag)
    return str(raw).split("'")[1] if raw and "'" in str(raw) else str(raw or "")


def require(actual, wanted, label, tolerance=READBACK_TOLERANCE):
    if isinstance(wanted, float):
        same = math.isclose(actual, wanted, rel_tol=0, abs_tol=tolerance)
    else:
        same = actual == wanted
    if not same:
        raise RuntimeError(f"{label}: expected {wanted!r}, read {actual!r}")


def vector(value):
    return value.x, value.y, value.z


def load_asset(unreal, path, kind):
    asset = unreal.load_asset(path)
    if not isinstance(asset, kind):
        raise RuntimeError(f"{path}: expected {kind.__name__}, got {asset}")
    return asset


def duplicate(unreal, source, target, kind):
    eal = unreal.EditorAssetLibrary
    if not eal.does_asset_exist(target):
        made = eal.duplicate_asset(source.get_path_name(), target)
        if made is None:
            raise RuntimeError(f"could not duplicate {source.get_path_name()} to {target}")
    asset = load_asset(unreal, target, kind)
    require(asset.get_outermost().get_name(), target, "duplicate package")
    return asset


def dirty_packages(unreal):
    editor = unreal.EditorLoadingAndSavingUtils
    return {package.get_name() for package in
            list(editor.get_dirty_content_packages()) + list(editor.get_dirty_map_packages())}


def save_and_reload(unreal, assets):
    for asset in assets:
        for attempt in range(6):
            if unreal.EditorAssetLibrary.save_loaded_asset(asset, False):
                break
            if attempt < 5:
                time.sleep(5)
        else:
            raise RuntimeError(f"could not save {asset.get_path_name()}")
    packages = [asset.get_outermost() for asset in assets]
    dirty = dirty_packages(unreal).intersection(package.get_name() for package in packages)
    if dirty:
        raise RuntimeError(f"packages still dirty after saving: {sorted(dirty)}")
    reloaded, message = unreal.EditorLoadingAndSavingUtils.reload_packages(packages)
    if not reloaded or str(message).strip():
        raise RuntimeError(f"could not reload saved packages: {message}")


def body_setups(unreal, physics):
    # SkeletalBodySetups is a protected property in UE 5.5. Iterate its instanced
    # body objects by outer, without assuming suffixes such as SkeletalBodySetup_9.
    by_bone = {}
    body_class = unreal.load_class(None, "/Script/Engine.SkeletalBodySetup")
    if body_class is None:
        raise RuntimeError("could not load the SkeletalBodySetup class")
    for body in unreal.ObjectIterator(body_class):
        if body.get_outer() != physics:
            continue
        bone = str(body.get_editor_property("bone_name"))
        if bone in by_bone:
            raise RuntimeError(f"duplicate collision body for {bone}")
        by_bone[bone] = body
    if not by_bone:
        raise RuntimeError(f"no collision bodies in {physics.get_path_name()}")
    return by_bone


def lifted_z(local_z, bone_z, scale_z, sphere_radius, radius_scale, target_bottom):
    bottom = bone_z + local_z * scale_z - sphere_radius * radius_scale
    return local_z + max(0.0, target_bottom - bottom) / scale_z


def sphere_plan(source, modifier, wanted):
    plan = {}
    for bone, body in source.items():
        geometry = body.get_editor_property("agg_geom")
        non_spheres = [kind for kind in OTHER_SHAPES if geometry.get_editor_property(kind)]
        if non_spheres:
            raise RuntimeError(f"{bone}: unsupported collision geometry {non_spheres}")
        spheres = geometry.get_editor_property("sphere_elems")
        if not spheres:
            plan[bone] = []
            continue
        transform = modifier.get_bone_transform(bone, True)
        scale = vector(transform.scale3d)
        rotation = transform.rotation.rotator()
        if min(scale) <= 0 or max(abs(rotation.roll), abs(rotation.pitch)) > 0.001:
            raise RuntimeError(f"{bone}: expected an upright collision body with positive scale")
        entries = []
        for sphere in spheres:
            name = str(sphere.get_editor_property("name"))
            x, y, z = vector(sphere.get_editor_property("center"))
            radius = sphere.get_editor_property("radius")
            height = lifted_z(z, transform.translation.z, scale[2], radius, min(scale), wanted)
            bottom = transform.translation.z + height * scale[2] - radius * min(scale)
            entries.append((sphere, name, (x, y, height), radius, bottom))
        plan[bone] = entries
    if not any(plan.values()):
        raise RuntimeError("source collision has no spheres")
    return plan


def collision(unreal, physics, plan, write):
    bodies = body_setups(unreal, physics)
    require(set(bodies), set(plan), "collision body bones")
    for bone, entries in plan.items():
        body = bodies[bone]
        geometry = body.get_editor_property("agg_geom").copy()
        if write:
            spheres = []
            for source, _, location, _, _ in entries:
                sphere = source.copy()
                sphere.set_editor_property("center", unreal.Vector(*location))
                spheres.append(sphere)
            geometry.set_editor_property("sphere_elems", spheres)
            body.set_editor_property("agg_geom", geometry)
            geometry = body.get_editor_property("agg_geom")
        for kind in OTHER_SHAPES:
            require(len(geometry.get_editor_property(kind)), 0, f"{bone}.{kind}")
        actual = list(geometry.get_editor_property("sphere_elems"))
        require(len(actual), len(entries), f"{bone}: sphere count")
        for sphere, (_, name, location, radius, bottom) in zip(actual, entries):
            label = f"{bone}.{name}"
            require(str(sphere.get_editor_property("name")), name, label + ".name")
            require(sphere.get_editor_property("radius"), radius, label + ".radius")
            for axis, got, expected in zip("xyz", vector(sphere.get_editor_property("center")), location):
                require(got, expected, label + "." + axis)
            if not write:
                say(label, "centre", tuple(round(v, 4) for v in location), "radius", radius,
                    f"bottom Z={bottom:+.3f} cm")


def running_gear(unreal, mesh, spec, write):
    roles = {"Road": unreal.TrackAxleRole.ROAD, "Steered": unreal.TrackAxleRole.STEERED}
    data_type = unreal.TrackRunningGearData
    user_data = list(mesh.get_editor_property("asset_user_data"))
    found = [data for data in user_data if isinstance(data, data_type)]
    if len(found) > 1:
        raise RuntimeError("multiple TrackRunningGearData objects on the output mesh")
    if found:
        require(found[0].get_outer(), mesh, "TrackRunningGearData owner before write")
    if write:
        axles = []
        for row in spec["axles"]:
            axle = unreal.TrackAxle()
            axle.set_editor_property("left_bone", row["left"])
            axle.set_editor_property("right_bone", row["right"])
            axle.set_editor_property("role", roles[row["role"]])
            axle.set_editor_property("radius", row["radius"])
            axles.append(axle)
        layout, tuning = unreal.TrackRunningGearLayout(), unreal.TrackSuspensionTuning()
        layout.set_editor_property("axles", axles)
        for name in LAYOUT_FIELDS:
            layout.set_editor_property(name, spec[name])
        for name, value in spec["tuning"].items():
            tuning.set_editor_property(name, value)
        data = found[0] if found else unreal.new_object(data_type, mesh)
        data.set_editor_property("layout", layout)
        data.set_editor_property("tuning", tuning)
        data.set_editor_property("track_material", None)
        if not found:
            mesh.set_editor_property("asset_user_data", user_data + [data])
        found = [entry for entry in mesh.get_editor_property("asset_user_data") if isinstance(entry, data_type)]
    require(len(found), 1, "TrackRunningGearData count")
    require(found[0].get_outer(), mesh, "TrackRunningGearData owner")
    require(found[0].get_editor_property("track_material"), None, "running gear track material")
    layout, tuning = (found[0].get_editor_property(name) for name in ("layout", "tuning"))
    for name in LAYOUT_FIELDS:
        require(layout.get_editor_property(name), spec[name], "layout." + name)
    for name, value in spec["tuning"].items():
        require(tuning.get_editor_property(name), value, "tuning." + name)
    axles = list(layout.get_editor_property("axles"))
    require(len(axles), len(spec["axles"]), "axle count")
    for index, (axle, row) in enumerate(zip(axles, spec["axles"]), 1):
        for side in ("left", "right"):
            require(str(axle.get_editor_property(side + "_bone")), row[side], f"axle {index} {side} bone")
        require(axle.get_editor_property("role"), roles[row["role"]], f"axle {index} role")
        require(axle.get_editor_property("radius"), row["radius"], f"axle {index} radius")
        if not write:
            say(f"axle {index}", row["left"], row["right"], row["role"], f"radius={row['radius']:.2f} cm")
    if not write:
        say("layout", {name: layout.get_editor_property(name) for name in LAYOUT_FIELDS})
        say("tuning", {name: tuning.get_editor_property(name) for name in TUNING_FIELDS})


def mesh_reference(unreal, mesh, spec):
    modifier = unreal.SkeletonModifier()
    if not modifier.set_skeletal_mesh(mesh):
        raise RuntimeError(f"could not read reference skeleton of {mesh.get_path_name()}")
    names = {str(bone) for bone in modifier.get_all_bone_names()}
    for row in spec["axles"]:
        for side in ("left", "right"):
            bone = row[side]
            if bone not in names:
                raise RuntimeError(f"{mesh.get_path_name()} is missing {bone}")
            got = vector(modifier.get_bone_transform(bone, True).translation)
            for axis, actual, expected in zip("xyz", got, row[side + "_centre"]):
                require(actual, expected, f"{bone} {axis} reference centre", 0.01)
    return modifier


def material_slots(mesh):
    return [(str(slot.get_editor_property("material_slot_name")),
             object_path(slot.get_editor_property("material_interface")))
            for slot in mesh.get_editor_property("materials")]


def build(unreal, spec, verify_only):
    mesh_path, skeleton_path, physics_path = asset_paths(spec)
    unreal.TrackRunningGearLayout().set_editor_property("max_steer_angle", spec["max_steer_angle"])
    source = load_asset(unreal, spec["meshes"][0], unreal.SkeletalMesh)
    old_skeleton = source.get_editor_property("skeleton")
    old_physics = source.get_editor_property("physics_asset")
    if not old_skeleton or not old_physics:
        raise RuntimeError("source mesh needs a skeleton and physics asset")
    originals = [source, old_skeleton, old_physics]
    protected = {asset.get_outermost().get_name() for asset in originals}
    output = {mesh_path, skeleton_path, physics_path}
    if protected & output:
        raise RuntimeError("source and output packages overlap")

    before = dirty_packages(unreal)
    try:
        if before & (protected | output):
            raise RuntimeError(f"relevant packages already dirty: {sorted(before & (protected | output))}")
        modifier = mesh_reference(unreal, source, spec)
        plan = sphere_plan(body_setups(unreal, old_physics), modifier,
                           spec["ground_z"] + spec["max_compression"] + CLEARANCE_MARGIN)
        preview = tag_path(unreal, old_physics.get_outermost().get_name(), "PreviewSkeletalMesh")
        if not verify_only:
            skeleton = duplicate(unreal, old_skeleton, skeleton_path, unreal.Skeleton)
            physics = duplicate(unreal, old_physics, physics_path, unreal.PhysicsAsset)
            mesh = duplicate(unreal, source, mesh_path, unreal.SkeletalMesh)
            # The VisibleAnywhere Skeleton property is read-only to set_editor_property.
            mesh.call_method("SetSkeleton", args=(skeleton,))
            mesh.set_editor_property("physics_asset", physics)
            if preview:
                unreal.AssetToolsHelpers.get_asset_tools().rename_referencing_soft_object_paths(
                    [physics.get_outermost()],
                    {unreal.SoftObjectPath(preview): unreal.SoftObjectPath(mesh.get_path_name())})
            running_gear(unreal, mesh, spec, write=True)
            collision(unreal, physics, plan, write=True)
            require(object_path(mesh.get_editor_property("skeleton")), object_path(skeleton), "mesh skeleton")
            require(object_path(mesh.get_editor_property("physics_asset")), object_path(physics), "mesh physics")
            if dirty_packages(unreal) - before - output:
                raise RuntimeError("unexpected dirty package before saving")
            save_and_reload(unreal, (skeleton, physics, mesh))

        mesh = load_asset(unreal, mesh_path, unreal.SkeletalMesh)
        skeleton = load_asset(unreal, skeleton_path, unreal.Skeleton)
        physics = load_asset(unreal, physics_path, unreal.PhysicsAsset)
        require(object_path(mesh.get_editor_property("skeleton")), object_path(skeleton), "saved mesh skeleton")
        require(object_path(mesh.get_editor_property("physics_asset")), object_path(physics), "saved mesh physics")
        if preview:
            require(tag_path(unreal, physics_path, "PreviewSkeletalMesh"), object_path(mesh), "saved physics preview mesh")
        require(object_path(source.get_editor_property("skeleton")), object_path(old_skeleton), "regular mesh skeleton")
        require(object_path(source.get_editor_property("physics_asset")), object_path(old_physics), "regular mesh physics")
        require(material_slots(mesh), material_slots(source), "saved mesh material slots")
        mesh_reference(unreal, mesh, spec)
        running_gear(unreal, mesh, spec, write=False)
        collision(unreal, physics, plan, write=False)
        require(dirty_packages(unreal) & output, set(), "saved output packages still dirty")
        say("verified", mesh_path, skeleton_path, physics_path)
    finally:
        after = dirty_packages(unreal)
        outside = {path for path in after if not path.startswith(spec["output_folder"] + "/")}
        new = after - before - output
        say("dirty packages outside SprungWheels:", "yes" if outside else "no", sorted(outside),
            "new unexpected:", sorted(new))
        if new:
            raise RuntimeError(f"unexpected dirty packages: {sorted(new)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gear", nargs="?", default=os.environ.get("WHEEL_GEAR", "Puma"))
    parser.add_argument("--verify-only", action="store_true")
    args = parser.parse_args()
    import unreal

    build(unreal, load_spec(args.gear), args.verify_only)


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        say("FAILED", error)
        raise

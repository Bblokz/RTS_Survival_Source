"""Build the selected WheelFleet gears in place. WHEEL_VERIFY=1 reads them back only."""
from contextlib import contextmanager
import json
import math
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import subprocess
import sys
from tempfile import NamedTemporaryFile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SAVED = ROOT / "Saved/WheelFleet"
BACKUP = SAVED / "backup"
ORIGINALS = SAVED / "original_spheres.json"
PACKAGE_SUFFIXES = (".uasset", ".uexp", ".ubulk", ".uptnl", ".m.ubulk", ".o.ubulk")

# The commandlet can execute this file without adding its directory to sys.path.
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
import build_wheels as wheels


def load_fleet_spec(gear):
    if not re.fullmatch(r"[A-Za-z0-9_][A-Za-z0-9_-]*", gear):
        raise ValueError(f"invalid gear name {gear!r}")
    spec = wheels.load_spec(gear)
    if not spec.get("bodies"):
        raise ValueError(f"{gear} needs an in-place gear spec with bodies")
    return spec


def package_stem(package):
    parts = PurePosixPath(package).parts
    if parts[:2] != ("/", "Game") or len(parts) < 3 or any(
            not re.fullmatch(r"[^.\\:]+", part) for part in parts[2:]):
        raise ValueError(f"expected a /Game package path, got {package!r}")
    return Path("Content", *parts[2:])


def package_files(tree, stem):
    return [stem.with_name(stem.name + suffix) for suffix in PACKAGE_SUFFIXES
            if (tree / stem.with_name(stem.name + suffix)).is_file()]


@contextmanager
def asset_lock():
    """Keep the backup and sphere ledger consistent across fleet builds and swaps."""
    SAVED.mkdir(parents=True, exist_ok=True)
    with (SAVED / ".assets.lock").open("a+b") as handle:
        try:
            if os.name == "nt":
                import msvcrt
                handle.seek(0)
                msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)
            else:
                import fcntl
                fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError as error:
            raise RuntimeError("another WheelFleet build or swap holds the asset lock") from error
        yield


def editor_status():
    result = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
                             str(ROOT / "Source/Tools/AgentEditor/status.ps1")], cwd=ROOT, check=True,
                            capture_output=True, text=True)
    lines = result.stdout.splitlines()
    if result.stderr.strip() or not lines:
        raise RuntimeError(f"could not read editor status: {result.stderr.strip()}")
    return lines[0].strip(), result.stdout.strip()


def atomic_write(path, write):
    path.parent.mkdir(parents=True, exist_ok=True)
    with NamedTemporaryFile(dir=path.parent, delete=False) as handle:
        temporary = Path(handle.name)
    try:
        write(temporary)
        temporary.replace(path)
    finally:
        temporary.unlink(missing_ok=True)


def backup_assets(packages):
    for package in packages:
        stem = package_stem(package)
        files = package_files(ROOT, stem)
        if stem.with_suffix(".uasset") not in files:
            raise FileNotFoundError(f"missing asset file for {package}")
        for relative in files:
            source, backup = ROOT / relative, BACKUP / relative
            if backup.exists():
                if source.read_bytes() != backup.read_bytes():
                    raise RuntimeError(f"original sphere record is missing and {relative} differs from its backup")
            else:
                atomic_write(backup, lambda temporary: shutil.copy2(source, temporary))


def sphere_snapshot(plan):
    return {bone: [[name, *centre, radius] for _, name, centre, radius, _ in entries]
            for bone, entries in plan.items()}


def lift_from_original(live, original, modifier, wanted):
    wheels.require(set(live), set(original), "original collision body bones")
    plan = {}
    for bone, entries in live.items():
        wheels.require(len(entries), len(original[bone]), f"{bone}: original sphere count")
        plan[bone] = []
        if not entries:
            continue
        transform = modifier.get_bone_transform(bone, True)
        bone_z, scale_z = transform.translation.z, transform.scale3d.z
        radius_scale = min(wheels.vector(transform.scale3d))
        for entry, saved in zip(entries, original[bone]):
            sphere, name, (x, y, _), radius, _ = entry
            old_name, old_x, old_y, old_z, old_radius = saved
            for label, actual, expected in zip(("name", "x", "y", "radius"),
                                                (name, x, y, radius), (old_name, old_x, old_y, old_radius)):
                wheels.require(actual, expected, f"{bone}.{name} original {label}")
            z = wheels.lifted_z(old_z, bone_z, scale_z, radius, radius_scale, wanted)
            bottom = bone_z + z * scale_z - radius * radius_scale
            plan[bone].append((sphere, name, (x, y, z), radius, bottom))
    return plan


def write_spheres(unreal, bodies, plan):
    for bone, entries in plan.items():
        if not entries:
            continue
        body = bodies[bone]
        geometry = body.get_editor_property("agg_geom").copy()
        spheres = []
        for sphere, _, centre, _, _ in entries:
            moved = sphere.copy()
            moved.set_editor_property("center", unreal.Vector(*centre))
            spheres.append(moved)
        geometry.set_editor_property("sphere_elems", spheres)
        body.set_editor_property("agg_geom", geometry)


def save_and_reload(unreal, assets):
    for asset in assets:
        if not unreal.EditorAssetLibrary.save_loaded_asset(asset, False):
            raise RuntimeError(f"could not save {asset.get_path_name()} (check for a file held by another editor)")
    packages = [asset.get_outermost() for asset in assets]
    dirty = wheels.dirty_packages(unreal) & {package.get_name() for package in packages}
    wheels.require(dirty, set(), "packages still dirty after saving")
    reloaded, message = unreal.EditorLoadingAndSavingUtils.reload_packages(packages)
    if not reloaded or str(message).strip():
        raise RuntimeError(f"could not reload the saved packages: {message}")


class WriteFailed(RuntimeError):
    pass


def build(unreal, spec, originals, verify_only):
    mesh_path = spec["meshes"][0]
    mesh = wheels.load_asset(unreal, mesh_path, unreal.SkeletalMesh)
    wheels.require(mesh.get_outermost().get_name(), mesh_path, "chassis package")
    physics = mesh.get_editor_property("physics_asset")
    if not isinstance(physics, unreal.PhysicsAsset):
        raise RuntimeError(f"{mesh_path} needs an existing physics asset")
    physics_path = physics.get_outermost().get_name()
    skeleton = wheels.object_path(mesh.get_editor_property("skeleton"))
    slots = wheels.material_slots(mesh)
    packages = {mesh_path, physics_path}
    before = wheels.dirty_packages(unreal)
    wheels.require(before & packages, set(), "relevant packages already dirty")

    modifier = wheels.mesh_reference(unreal, mesh, spec)
    bone_names = {str(bone).lower() for bone in modifier.get_all_bone_names()}
    bodies = wheels.body_setups(unreal, physics)
    for bone, body in bodies.items():
        if bone.lower() not in bone_names and body.get_editor_property("agg_geom").get_editor_property("sphere_elems"):
            raise RuntimeError(f"{physics_path}: collision spheres on missing bone {bone}")
    # A target of -infinity reads and validates the spheres without raising them.
    live = wheels.sphere_plan(bodies, modifier, -math.inf)
    original = originals.get(mesh_path)
    if original is None:
        if verify_only:
            raise RuntimeError(f"no original spheres recorded for {mesh_path}")
        original = {"physics": physics_path, "bodies": sphere_snapshot(live)}
    wheels.require(physics_path, original["physics"], "original physics package")
    wanted = spec["ground_z"] + spec["max_compression"] + wheels.CLEARANCE_MARGIN
    plan = lift_from_original(live, original["bodies"], modifier, wanted)

    if not verify_only:
        if mesh_path not in originals:
            if any(row["physics"] == physics_path for row in originals.values()):
                raise RuntimeError(f"{physics_path} already has an original sphere record for another chassis")
            backup_assets((mesh_path, physics_path))
            recorded = {**originals, mesh_path: original}
            atomic_write(ORIGINALS, lambda p: p.write_text(json.dumps(recorded, indent=2) + "\n", encoding="utf-8"))
            originals[mesh_path] = original
        for package in packages:
            if not (BACKUP / package_stem(package)).with_suffix(".uasset").is_file():
                raise RuntimeError(f"missing original backup for {package}")
        try:
            wheels.running_gear(unreal, mesh, spec, write=True)
            write_spheres(unreal, bodies, plan)
            wheels.require(wheels.dirty_packages(unreal) - before - packages, set(), "unexpected dirty packages")
            save_and_reload(unreal, (physics, mesh))
        except Exception as error:
            raise WriteFailed(str(error)) from error

    mesh = wheels.load_asset(unreal, mesh_path, unreal.SkeletalMesh)
    physics = wheels.load_asset(unreal, physics_path, unreal.PhysicsAsset)
    wheels.require(wheels.object_path(mesh.get_editor_property("physics_asset")), wheels.object_path(physics), "mesh physics")
    wheels.require(wheels.object_path(mesh.get_editor_property("skeleton")), skeleton, "mesh skeleton")
    wheels.require(wheels.material_slots(mesh), slots, "mesh material slots")
    wheels.running_gear(unreal, mesh, spec, write=False)
    wheels.collision(unreal, physics, plan, write=False)
    wheels.require(wheels.dirty_packages(unreal) - before, set(), "packages dirty after readback")
    return mesh_path, physics_path


def build_gears(unreal, gears, verify_only):
    try:
        originals = json.loads(ORIGINALS.read_text(encoding="utf-8")) if ORIGINALS.exists() else {}
    except (OSError, ValueError) as error:
        for gear in gears:
            wheels.say("FAILED", gear, f"could not read {ORIGINALS.name}: {error}")
        raise
    failed, stopped = [], False
    for gear in gears:
        if stopped:
            wheels.say("FAILED", gear, "skipped after a write or save error")
            continue
        try:
            paths = build(unreal, load_fleet_spec(gear), originals, verify_only)
            wheels.say("BUILT", gear, "verified only" if verify_only else "saved and verified", *paths)
        except Exception as error:
            wheels.say("FAILED", gear, error)
            failed.append(gear)
            stopped = isinstance(error, WriteFailed)
    if failed:
        raise RuntimeError("could not build or verify " + ", ".join(failed))


def main():
    import unreal

    gears = list(dict.fromkeys(os.environ.get("WHEEL_GEARS", "").split()))
    if not gears:
        raise ValueError("set WHEEL_GEARS to the space-separated names of the gears")
    if os.environ.get("WHEEL_VERIFY") == "1":
        build_gears(unreal, gears, verify_only=True)
        return
    started = False
    try:
        with asset_lock():
            status, advice = editor_status()
            if status != "AWAY" and not (status == "WORKING" and "It has no MCP:" in advice):
                raise RuntimeError(f"editor status blocks headless asset changes: {' '.join(advice.splitlines())}")
            started = True
            build_gears(unreal, gears, verify_only=False)
    except (OSError, RuntimeError, subprocess.SubprocessError) as error:
        if not started:
            for gear in gears:
                wheels.say("FAILED", gear, error)
        raise


if __name__ == "__main__":
    main()

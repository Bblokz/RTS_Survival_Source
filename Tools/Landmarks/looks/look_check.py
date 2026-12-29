"""Read-only check of live landmark looks. CHECK optionally selects comma-separated assets."""
import math
import os
from pathlib import Path
import sys

import unreal as X

sys.path.insert(0, str(Path(__file__).resolve().parent))
from look_install import (A, COMPRESSION, E, HOME, HOLES_MASTER, MASTER,
                          facts, grain_tile, load, log, mesh_paths, package, read_dump, slot_names)


def require(condition, reason, failures):
    if not condition:
        failures.append(reason)


def check_instance(path, parent, name, tile, variation, failures, holes=False):
    instance = load(path)
    if not isinstance(instance, X.MaterialInstanceConstant):
        failures.append(f"{path}: expected a material instance")
        return
    actual_parent = package(instance.get_editor_property("parent"))
    actual_tile = E.get_material_instance_scalar_parameter_value(instance, "GrainTile")
    actual_variation = E.get_material_instance_scalar_parameter_value(instance, "InstanceVariation")
    log(f"{path} parent={actual_parent} GrainTile={actual_tile:g} InstanceVariation={actual_variation:g}")
    require(actual_parent == parent, f"{path}: parent {actual_parent}", failures)
    require(math.isclose(actual_tile, tile, abs_tol=1e-4), f"{path}: GrainTile {actual_tile}, expected {tile}", failures)
    require(math.isclose(actual_variation, variation, abs_tol=1e-4),
            f"{path}: InstanceVariation {actual_variation}, expected {variation}", failures)
    for suffix, compression in COMPRESSION.items():
        texture = E.get_material_instance_texture_parameter_value(instance, suffix)
        actual = package(texture)
        expected = f"{HOME}/Textures/T_LL_{name}_{suffix}"
        actual_compression = texture.get_editor_property("compression_settings") if texture else None
        srgb = texture.get_editor_property("srgb") if texture else None
        log(f"{path} {suffix} texture={actual} compression={actual_compression} sRGB={srgb}")
        require(actual == expected, f"{path}: {suffix} texture {actual}, expected {expected}", failures)
        require(actual_compression == compression and srgb == (suffix == "BC"),
                f"{path}: {suffix} compression/sRGB = {actual_compression}/{srgb}", failures)
    if holes:
        columns = E.get_material_instance_scalar_parameter_value(instance, "WallGridColumns")
        overrides = instance.get_editor_property("base_property_overrides")
        two_sided = overrides.get_editor_property("override_two_sided") and overrides.get_editor_property("two_sided")
        log(f"{path} WallGridColumns={columns:g} two_sided={two_sided}")
        require(columns == 0 and two_sided, f"{path}: expected two-sided holes with grid disabled", failures)


def check_mesh(path, expected, instance, editor, failures):
    mesh = load(path)
    actual = facts(mesh, editor)
    materials = [package(slot.material_interface) for slot in mesh.static_materials]
    log(f"{path} slots={list(zip(actual['slots'], materials))}")
    log(f"{path} uv={actual['uv']} triangles={actual['tris']} bounds={actual['min']}..{actual['max']} "
        f"collision simple={actual['simple']} convex={actual['convex']} trace={actual['trace']} "
        f"lightmap={actual['lm']} nav={actual['nav']}")
    require(actual["slots"] == slot_names(expected), f"{path}: slot names/order", failures)
    require(all(mat == instance for mat in materials), f"{path}: material per slot {materials}", failures)
    require(actual["uv"] == 3, f"{path}: UV channels {actual['uv']}", failures)
    for edge in ("min", "max"):
        require(all(abs(a - b) <= 1 for a, b in zip(actual[edge], expected[edge])),
                f"{path}: {edge} bounds {actual[edge]}", failures)
    require(0 <= expected["tris"] - actual["tris"] < expected["tris"] * 0.01,
            f"{path}: triangles {actual['tris']}, expected {expected['tris']}", failures)
    require(actual["lm"][1] == expected["lm"], f"{path}: lightmap coordinate index {actual['lm'][1]}", failures)
    require(actual["lods"] == expected["lods"] and actual["nanite"] == expected["nanite"],
            f"{path}: LOD or Nanite settings", failures)


def check_blueprint(look, paths, holes_instance, failures):
    path = look.get("bp") or look.get("check_bp")
    if not path:
        log(f"{look['name']} mesh actors have no Blueprint or damaged_materials")
        return
    blueprint = load(path)
    kit = "check_bp" in look
    generated_class = blueprint.generated_class()
    cdo = X.get_default_object(generated_class)
    meshes = set()
    damage = 0
    # Reading saved templates avoids the SubobjectData gatherer's inherited override creation.
    for obj in X.ObjectIterator(X.ActorComponent):
        if obj.get_outer() not in (generated_class, cdo):
            continue
        if isinstance(obj, X.StaticMeshComponent):
            mesh = package(obj.get_editor_property("static_mesh"))
            if mesh not in paths:
                continue
            meshes.add(mesh)
            overrides = [package(mat) for mat in obj.get_editor_property("override_materials")]
            log(f"{path} {obj.get_name()} mesh={mesh} overrides={overrides}")
            require(not any(overrides) if kit else not overrides, f"{path}/{obj.get_name()}: material overrides", failures)
            if kit:
                require(isinstance(obj, X.InstancedStaticMeshComponent),
                        f"{path}/{obj.get_name()}: expected an instanced static mesh component", failures)
        elif obj.get_class().get_name() == "WallHoleDamageComponent":
            damage += 1
            materials = [package(mat) for mat in obj.get_editor_property("damaged_materials")]
            log(f"{path} {obj.get_name()} damaged_materials={materials}")
            expected = [holes_instance if use_holes else None for use_holes in look.get("holes", ())]
            require(materials == expected, f"{path}/{obj.get_name()}: damaged_materials {materials}", failures)
    missing = set(paths) - meshes
    require(not missing, f"{path}: missing mesh component(s) for {sorted(missing)}", failures)
    require(damage == (0 if kit else 1), f"{path}: WallHoleDamage component count {damage}", failures)
    if not damage:
        log(f"{path} damaged_materials=None")


def run():
    failures = []
    try:
        dump = read_dump()
        editor = X.get_editor_subsystem(X.StaticMeshEditorSubsystem)
        keys = [key.strip() for key in os.environ.get("CHECK", ",".join(A)).split(",")]
        for key in keys:
            if key not in A:
                failures.append(f"Unknown look {key!r}")
                continue
            look = A[key]
            name = look["name"]
            instance = f"{HOME}/MI_LL_{name}"
            holes = f"{HOME}/Holes/MI_LL_{name}_WallHoles" if "holes" in look else None
            variation = look.get("instance_variation", 0.0)
            try:
                tile = grain_tile(key)
                check_instance(instance, MASTER, name, tile, variation, failures)
            except Exception as error:
                failures.append(f"{instance}: {error}")
            if holes:
                try:
                    check_instance(holes, HOLES_MASTER, name, grain_tile(key), variation, failures, holes=True)
                except Exception as error:
                    failures.append(f"{holes}: {error}")
            paths = mesh_paths(look, dump)
            for path in paths:
                try:
                    check_mesh(path, dump[path], instance, editor, failures)
                except Exception as error:
                    failures.append(f"{path}: {error}")
            try:
                check_blueprint(look, paths, holes, failures)
            except Exception as error:
                failures.append(f"{name} Blueprint: {error}")
    except Exception as error:
        failures.append(str(error))
    log("CHECK FAILED " + " | ".join(failures) if failures else "CHECK ok")


if __name__ == "__main__":
    run()

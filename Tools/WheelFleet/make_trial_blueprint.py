"""Unreal editor Python. Create the private child Blueprint for a sprung-wheel trial."""
import argparse
import os
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_wheels import (asset_paths, dirty_packages, load_asset, load_spec, object_path,
                          require, save_and_reload, say, tag_path)


TRACK = "TrackMesh"


def existing_track(unreal, blueprint):
    """Read the authored template without creating an inherited override."""
    generated = blueprint.generated_class()
    if not generated:
        raise RuntimeError(f"{blueprint.get_path_name()} has no generated class")
    template = unreal.find_object(None, f"{generated.get_path_name()}:{TRACK}_GEN_VARIABLE")
    if template is None:
        default = unreal.get_default_object(generated)
        template = unreal.find_object(None, f"{default.get_path_name()}:{TRACK}")
    if not isinstance(template, unreal.SkeletalMeshComponent):
        raise RuntimeError(f"could not read authored {TRACK} on {blueprint.get_path_name()}")
    return template


def child_track(unreal, blueprint):
    subobjects = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    for handle in subobjects.k2_gather_subobject_data_for_blueprint(blueprint):
        data = subobjects.k2_find_subobject_data_from_handle(handle)
        if str(library.get_variable_name(data)) == TRACK:
            template = library.get_object_for_blueprint(data, blueprint)
            if isinstance(template, unreal.SkeletalMeshComponent):
                require(template.get_outermost(), blueprint.get_outermost(), "child TrackMesh package")
                return template
    raise RuntimeError(f"could not create the inherited {TRACK} override")


def properties(component):
    return {
        "mesh": object_path(component.get_editor_property("skeletal_mesh_asset")),
        "override_materials": [object_path(material) for material in component.get_editor_property("override_materials")],
        "animation_mode": component.get_editor_property("animation_mode"),
        "anim_class": object_path(component.get_editor_property("anim_class")),
        "physics_asset_override": object_path(component.get_editor_property("physics_asset_override")),
    }


def changed_by_us(unreal, packages):
    """Loading a vehicle recompiles its Niagara effects and marks them dirty in memory. Nothing here saves them."""
    def is_effect(package):
        data = unreal.EditorAssetLibrary.find_asset_data(package)
        return str(data.get_editor_property("asset_class_path").get_editor_property("asset_name")).startswith("Niagara")
    return {package for package in packages if not is_effect(package)}


def make_trial(unreal, spec, verify_only):
    eal = unreal.EditorAssetLibrary
    parent_path = spec["parent_blueprint"]
    output = spec["output_folder"]
    name = parent_path.rsplit("/", 1)[-1] + "_SprungWheels"
    path = output + "/" + name
    mesh_path, _, _ = asset_paths(spec)
    before = dirty_packages(unreal)
    try:
        if before & {parent_path, path, *asset_paths(spec)}:
            raise RuntimeError("parent, trial Blueprint or trial mesh assets are already dirty")
        parent = load_asset(unreal, parent_path, unreal.Blueprint)
        parent_class = eal.load_blueprint_class(parent_path)
        if parent_class is None:
            raise RuntimeError(f"could not load parent class: {parent_path}")
        parent_class_path = parent_class.get_path_name()
        regular_mesh = load_asset(unreal, spec["meshes"][0], unreal.SkeletalMesh)
        mesh = load_asset(unreal, mesh_path, unreal.SkeletalMesh)
        original = properties(existing_track(unreal, parent))
        require(original["mesh"], object_path(regular_mesh), "parent TrackMesh")
        require(original["physics_asset_override"], None, "parent TrackMesh physics override")
        wanted = dict(original, mesh=object_path(mesh))

        if eal.does_asset_exist(path):
            blueprint = load_asset(unreal, path, unreal.Blueprint)
            require(tag_path(unreal, path, "ParentClass"), parent_class_path, "existing trial parent")
        elif verify_only:
            raise RuntimeError(f"trial Blueprint does not exist: {path}")
        else:
            factory = unreal.BlueprintFactory()
            factory.set_editor_property("parent_class", parent_class)
            blueprint = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
                name, output, unreal.Blueprint, factory)
            if blueprint is None:
                raise RuntimeError(f"could not create child Blueprint: {path}")

        if not verify_only:
            template = child_track(unreal, blueprint)
            if object_path(template.get_editor_property("skeletal_mesh_asset")) != object_path(mesh):
                template.set_editor_property("skeletal_mesh_asset", mesh)
            require(properties(template), wanted, "child TrackMesh before compile")
            unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
            require(properties(existing_track(unreal, blueprint)), wanted, "compiled child TrackMesh")
            require(properties(existing_track(unreal, parent)), original, "parent TrackMesh after compile")
            if changed_by_us(unreal, dirty_packages(unreal) - before - {path}):
                raise RuntimeError("unexpected dirty package before saving the child")
            save_and_reload(unreal, (blueprint,))

        blueprint = load_asset(unreal, path, unreal.Blueprint)
        require(tag_path(unreal, path, "ParentClass"), parent_class_path, "saved trial parent")
        require(properties(existing_track(unreal, blueprint)), wanted, "saved child TrackMesh")
        require(properties(existing_track(unreal, parent)), original, "saved parent TrackMesh")
        require(path in dirty_packages(unreal), False, "saved trial package is dirty")
        say("verified", blueprint.generated_class().get_path_name(), "TrackMesh", wanted["mesh"],
            "override materials", wanted["override_materials"])
        say("parent still has regular mesh", original["mesh"])
    finally:
        after = dirty_packages(unreal)
        outside = {package for package in after if not package.startswith(output + "/")}
        new = changed_by_us(unreal, after - before - {path})
        say("dirty packages outside SprungWheels:", "yes" if outside else "no", len(outside),
            "new unexpected:", sorted(new))
        if new:
            raise RuntimeError(f"unexpected dirty packages: {sorted(new)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gear", nargs="?", default=os.environ.get("WHEEL_GEAR", "Puma"))
    parser.add_argument("--verify-only", action="store_true")
    args = parser.parse_args()
    import unreal

    make_trial(unreal, load_spec(args.gear), args.verify_only)


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        say("FAILED", error)
        raise

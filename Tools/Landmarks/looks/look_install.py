"""Install painted landmark looks from a UE 5.5 Python commandlet.

LOOK=gate:A2,column:A2
LOOK=flak_damaged:F,flak_light:F
LOOK=hall:A2,vaults:A2
LOOK=reichstag:C2
DRY=1 uses isolated, unsaved packages and leaves the Blueprints alone.
"""
import json
import os
from pathlib import Path
import time
import uuid

import unreal as X

ROOT = Path("D:/UE5Projects/RTS_Survival/Saved/LandmarkLooks")
ENV = "/Game/RTS_Survival/Blueprints/Environment/"
BERLIN = ENV + "Berlin/"
BREWERY = BERLIN + "BreweryEnclave/"
REICHSTAG = BERLIN + "ReichstagRuin/"
HOME = ENV + "Landmarks/Looks"
MASTER = HOME + "/M_LandmarkLook"
HOLES_MASTER = MASTER + "_WallHoles"

A = {
    "gate": dict(name="BrandenburgGate", mesh=ENV + "Landmarks/BrandenburgGate/SM_BrandenburgGate_Ruin",
                 bp=ENV + "Landmarks/BrandenburgGate/BP_BrandenburgGateRuin", holes=(1, 1, 0, 0)),
    "column": dict(name="VictoryColumn", mesh=BERLIN + "Boulevard/SM_BLV_VictoryColumn",
                   bp=BERLIN + "Boulevard/BP_BLV_VictoryColumn", holes=(1, 1, 0, 0)),
    "flak_damaged": dict(name="FlakTowerDamaged", mesh=BERLIN + "FlakTower/SM_BF_FlakTower_Damaged"),
    "flak_light": dict(name="FlakTowerLight", mesh=BERLIN + "FlakTower/SM_BF_FlakTower_LightDamage"),
    "hall": dict(name="BreweryHall", mesh=BREWERY + "Meshes/SM_Berlin_BreweryHall",
                 bp=BREWERY + "Blueprints/BP_Berlin_BreweryHall", holes=(1, 0, 1, 0)),
    "vaults": dict(name="BreweryVaults", mesh=BREWERY + "Meshes/SM_Berlin_BreweryVaults",
                   bp=BREWERY + "Blueprints/BP_Berlin_BreweryVaults", holes=(1, 0, 1)),
    "reichstag": dict(name="Reichstag", mesh_prefix=REICHSTAG + "Mesh/SM_RT_", mesh_count=20,
                      fbx_folder="reichstag", instance_variation=0.24,
                      check_bp=REICHSTAG + "BP_ReichstagRuin_B2"),
}
L = X.EditorAssetLibrary
E = X.MaterialEditingLibrary
C = X.TextureCompressionSettings
COMPRESSION = {"BC": C.TC_DEFAULT, "N": C.TC_NORMALMAP, "RAOM": C.TC_MASKS}


def log(message):
    X.log_warning(f"PBR {message}")


def package(asset):
    return asset.get_path_name().split(".", 1)[0] if asset else None


def load(path):
    asset = X.load_asset(path)
    assert asset, f"Missing asset {path}"
    return asset


def read_dump():
    return json.loads((ROOT / "dump.json").read_text())["mesh"]


def mesh_paths(look, dump):
    if "mesh" in look:
        return [look["mesh"]]
    paths = sorted(path for path in dump if path.startswith(look["mesh_prefix"]))
    assert len(paths) == look["mesh_count"], f"{look['name']}: expected {look['mesh_count']} meshes, got {len(paths)}"
    return paths


def grain_tile(key):
    info = json.loads((ROOT / "work" / key / "geo" / "info.json").read_text())
    return round(4096 / info["px_per_m"] / 1.6)


def blueprint_objects(bp):
    subsystem = X.get_engine_subsystem(X.SubobjectDataSubsystem)
    library = X.SubobjectDataBlueprintFunctionLibrary
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(bp):
        obj = library.get_object_for_blueprint(library.get_data(handle), bp)
        if obj:
            yield obj


def save(asset):
    for attempt in range(60):
        if L.save_loaded_asset(asset, False):
            log(f"saved {asset.get_path_name()}")
            return
        if attempt < 59:
            time.sleep(5)
    raise RuntimeError(f"Save failed {asset.get_path_name()}")


def held_files(packages):
    """Package files open in OTHER programs (Unreal cannot replace those). Our own handles do not count: saving releases them."""
    import subprocess
    files = [str(ROOT.parents[1] / "Content" / (name[len("/Game/"):] + ".uasset")) for name in packages]
    listing = ROOT / "sol" / f"holders_{os.getpid()}.txt"
    listing.write_text("\n".join(files))
    out = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(ROOT / "sol" / "holders.ps1"),
                          "-List", str(listing), "-Ignore", str(os.getpid())], capture_output=True, text=True).stdout
    listing.unlink()
    assert "HOLDERS CHECKED" in out, "holder check did not run: " + out[-300:]
    return sorted({line[5:] for line in out.splitlines() if line.startswith("HELD ")})


def wait_until_free(packages, seconds):
    end = time.time() + seconds
    while True:
        held = held_files(packages)
        if not held:
            return
        assert time.time() < end, f"NOTHING SAVED, files held by another program: {held}"
        time.sleep(2)


def import_asset(tools, file, folder, name, options=None):
    task = X.AssetImportTask()
    task.filename = file.as_posix()
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.save = False
    task.replace_existing = True
    task.replace_existing_settings = False
    if options:
        task.options = options
    tools.import_asset_tasks([task])
    assert len(task.imported_object_paths) == 1, f"Expected one import from {file}: {task.imported_object_paths}"
    asset = load(task.imported_object_paths[0])
    assert package(asset) == f"{folder}/{name}", f"Wrong reimport destination for {file}: {package(asset)}"
    return asset


def mesh_options():
    options = X.FbxImportUI()
    options.import_mesh = True
    options.import_as_skeletal = False
    options.import_materials = False
    options.import_textures = False
    options.mesh_type_to_import = X.FBXImportType.FBXIT_STATIC_MESH
    data = options.static_mesh_import_data
    for prop, value in (
        ("combine_meshes", True),
        ("auto_generate_collision", False),
        ("generate_lightmap_u_vs", False),
        ("vertex_color_import_option", X.VertexColorImportOption.IGNORE),
        ("normal_import_method", X.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS),
    ):
        data.set_editor_property(prop, value)
    return options


def facts(mesh, editor):
    bbox = mesh.get_bounding_box()
    body = mesh.get_editor_property("body_setup")
    try:
        nav = mesh.get_editor_property("has_navigation_data")
    except Exception:
        nav = mesh.get_editor_property("b_has_navigation_data")
    return dict(
        min=(bbox.min.x, bbox.min.y, bbox.min.z),
        max=(bbox.max.x, bbox.max.y, bbox.max.z),
        tris=mesh.get_num_triangles(0),
        slots=[str(slot.material_slot_name) for slot in mesh.static_materials],
        convex=editor.get_convex_collision_count(mesh),
        simple=editor.get_simple_collision_count(mesh),
        trace=body.get_editor_property("collision_trace_flag"),
        uv=editor.get_num_uv_channels(mesh, 0),
        lods=mesh.get_num_lods(),
        nanite=mesh.get_editor_property("nanite_settings").enabled,
        lm=(mesh.get_editor_property("light_map_resolution"), mesh.get_editor_property("light_map_coordinate_index")),
        df=mesh.get_editor_property("generate_mesh_distance_field"),
        nav=nav,
    )


def slot_names(dump_facts):
    return [slot for slot, _ in dump_facts["slots"]]


def mesh_differences(before, after):
    for key, old in before.items():
        new = after[key]
        if key == "uv":
            if new != 3:
                yield f"expected 3 UV channels, got {new}"
        elif old != new:
            if key in ("min", "max") and max(abs(a - b) for a, b in zip(old, new)) <= 1:
                continue
            if key == "tris" and 0 <= old - new < old * 0.01:
                continue
            yield f"{key} changed from {old!r} to {new!r}"


def reimport_mesh(path, file, expected, dry_folder, tools, editor):
    live = load(path)
    before = facts(live, editor)
    assert before["slots"] == slot_names(expected), f"Live slot order differs from dump: {path}"
    folder, name = path.rsplit("/", 1)
    if dry_folder:
        folder = dry_folder + "/Meshes"
        copied = L.duplicate_asset(path, f"{folder}/{name}")
        assert copied and package(copied) == f"{folder}/{name}", f"Dry-run duplicate failed: {path}"
        duplicate_facts = facts(copied, editor)
        assert duplicate_facts == before, f"{path}: dry-run duplicate differs from live mesh: {duplicate_facts}, expected {before}"
    reimported = import_asset(tools, file, folder, name, mesh_options())
    if reimported.get_editor_property("light_map_coordinate_index") != before["lm"][1]:
        # The importer moves the lightmap channel behind the last UV channel on some meshes. Keep the old one, never generate.
        build = editor.get_lod_build_settings(reimported, 0)
        log(f"{path} lightmap index reset, generate was {build.get_editor_property('generate_lightmap_u_vs')}")
        build.set_editor_property("generate_lightmap_u_vs", False)
        build.set_editor_property("dst_lightmap_index", before["lm"][1])
        editor.set_lod_build_settings(reimported, 0, build)
        reimported.set_editor_property("light_map_coordinate_index", before["lm"][1])
    after = facts(reimported, editor)
    log(f"{path} before {before}")
    log(f"{path} after  {after}")
    problems = list(mesh_differences(before, after))
    assert not problems, f"{path}: " + "; ".join(problems)
    return reimported


def make_textures(tools, folder, name, files):
    textures = {}
    for suffix, compression in COMPRESSION.items():
        texture = import_asset(tools, files[suffix], folder, f"T_LL_{name}_{suffix}")
        texture.set_editor_property("compression_settings", compression)
        texture.set_editor_property("srgb", suffix == "BC")
        group = X.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if suffix == "N" else X.TextureGroup.TEXTUREGROUP_WORLD
        texture.set_editor_property("lod_group", group)
        textures[suffix] = texture
    return textures


def set_painted_parameters(instance, textures, tile, variation):
    for parameter, texture in textures.items():
        E.set_material_instance_texture_parameter_value(instance, parameter, texture)
    E.set_material_instance_scalar_parameter_value(instance, "GrainTile", tile)
    if variation is not None:
        E.set_material_instance_scalar_parameter_value(instance, "InstanceVariation", variation)


def make_instance(tools, folder, name, master, textures, tile, variation):
    name = f"MI_LL_{name}"
    path = f"{folder}/{name}"
    instance = load(path) if L.does_asset_exist(path) else tools.create_asset(
        name, folder, X.MaterialInstanceConstant, X.MaterialInstanceConstantFactoryNew(),
    )
    assert instance, f"Create failed: {path}"
    E.set_material_instance_parent(instance, master)
    set_painted_parameters(instance, textures, tile, variation)
    E.update_material_instance(instance)
    for parameter, texture in textures.items():
        assert E.get_material_instance_texture_parameter_value(instance, parameter) == texture, f"{path}: {parameter}"
    assert E.get_material_instance_scalar_parameter_value(instance, "GrainTile") == tile, f"{path}: GrainTile"
    if variation is not None:
        actual = E.get_material_instance_scalar_parameter_value(instance, "InstanceVariation")
        assert abs(actual - variation) < 1e-4, f"{path}: InstanceVariation is {actual}"
    return instance


def inspect_holes_blueprint(path, mesh_path):
    bp = load(path)
    meshes = []
    damage = []
    for obj in blueprint_objects(bp):
        if isinstance(obj, X.StaticMeshComponent) and package(obj.get_editor_property("static_mesh")) == mesh_path:
            meshes.append(obj)
        if obj.get_class().get_name() == "WallHoleDamageComponent":
            damage.append(obj)
    assert meshes and len(damage) == 1, f"{path}: expected mesh components and exactly one WallHoleDamageComponent"
    return bp, meshes, damage[0]


def make_holes(look, mesh, instance, textures, tile):
    helper = ROOT.parents[1] / "Source/Tools/WallChunks/make_wall_holes_material.py"
    scope = {}
    exec(compile(helper.read_bytes(), str(helper), "exec"), scope)
    name = f"MI_LL_{look['name']}_WallHoles"
    hole_path = f"{HOME}/Holes/{name}"
    # The helper copies parameters on first creation. Refresh existing instances on reruns.
    if L.does_asset_exist(hole_path):
        set_painted_parameters(load(hole_path), textures, tile, look.get("instance_variation"))
    holes = scope["make_holes_instance"](package(instance), HOME + "/Holes", mesh,
                                         grid_axis=None, two_sided=True, name=name)
    assert package(holes) == hole_path, f"{look['name']}: wrong holes instance"
    return holes


def update_holes_blueprint(key, setup, holes, slot_mask):
    bp, mesh_components, damage = setup
    for obj in mesh_components:
        overrides = [package(material) for material in obj.get_editor_property("override_materials")]
        log(f"{key} component {obj.get_name()} overrides {overrides}")
        obj.set_editor_property("override_materials", [])
    materials = [holes if use_holes else None for use_holes in slot_mask]
    damage.set_editor_property("damaged_materials", materials)
    X.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)


def run():
    dry_folder = f"/Game/__LandmarkLooksTmp/Dry_{uuid.uuid4().hex}" if os.environ.get("DRY") == "1" else None
    if dry_folder:
        # UE 5.5 AssetTools saves duplicates automatically when a provider is enabled.
        assert not X.SourceControl.is_enabled(), "Disable the source control provider for an unsaved DRY run"
    tools = X.AssetToolsHelpers.get_asset_tools()
    editor = X.get_editor_subsystem(X.StaticMeshEditorSubsystem)
    dump = read_dump()
    master = load(MASTER)
    jobs = []
    for selection in os.environ["LOOK"].split(","):
        key, variant = selection.strip().split(":")
        look = A[key]
        files = {suffix: ROOT / "work" / key / "out" / f"{variant}_{suffix}.png" for suffix in COMPRESSION}
        paths = mesh_paths(look, dump)
        fbxs = [ROOT / "ue_live" / look["fbx_folder"] / (path.rsplit("/", 1)[-1] + ".fbx")
                if "fbx_folder" in look else ROOT / "ue_live" / f"{key}.fbx" for path in paths]
        for file in [*files.values(), *fbxs]:
            assert file.is_file(), f"Missing input {file}"
        if "bp" in look:
            load(HOLES_MASTER)
            assert len(look["holes"]) == len(dump[paths[0]]["slots"]), key
            load(look["bp"])
        jobs.append((key, variant, look, paths, fbxs, files, grain_tile(key)))

    for key, variant, look, paths, fbxs, files, tile in jobs:
        # Reimport with saving disabled. Validate the entire kit before the first package save.
        fbx_flag = "Interchange.FeatureFlags.Import.FBX"
        previous = None
        if key not in ("gate", "column"):
            # The original importers for these Berlin meshes use the legacy FBX factory.
            previous = X.SystemLibrary.get_console_variable_int_value(fbx_flag)
            X.SystemLibrary.execute_console_command(None, f"{fbx_flag} 0")
        try:
            meshes = [reimport_mesh(path, file, dump[path], dry_folder, tools, editor)
                      for path, file in zip(paths, fbxs)]
        finally:
            if previous is not None:
                X.SystemLibrary.execute_console_command(None, f"{fbx_flag} {previous}")
        setup = inspect_holes_blueprint(look["bp"], paths[0]) if "bp" in look and not dry_folder else None
        folder = dry_folder or HOME
        textures = make_textures(tools, folder + "/Textures", look["name"], files)
        instance = make_instance(tools, folder, look["name"], master, textures, tile, look.get("instance_variation"))
        for mesh in meshes:
            for slot in range(len(mesh.static_materials)):
                mesh.set_material(slot, instance)
            assert all(slot.material_interface == instance for slot in mesh.static_materials), package(mesh)

        if dry_folder:
            log(f"DRY ok {key} {variant} ({len(meshes)} meshes)")
            continue
        # All files of this look must be free before the first save, so a kit is never half installed.
        wait_until_free([*paths, *([look["bp"]] if "bp" in look else []), *(package(a) for a in (*textures.values(), instance))], 240)
        for asset in [*textures.values(), instance]:
            save(asset)
        holes = make_holes(look, meshes[0], instance, textures, tile) if setup else None
        for mesh in meshes:
            save(mesh)
        if setup:
            update_holes_blueprint(key, setup, holes, look["holes"])
        log(f"INSTALLED {key} {variant} ({len(meshes)} meshes)")


if __name__ == "__main__":
    run()

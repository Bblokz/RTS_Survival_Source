"""Writes the game meshes of the Roof Grenade Launcher kit icon as OBJ for the Blender render
(render_roof_grenade_icon.py): the Puma turret and hull, the kit gunner's soldier posed with a rifle aim animation, and
the grenade launcher in his hands (placed with the gunner Blueprint's GunSocket + WeaponMesh transform).

Skeletal FBX export asserts under -nullrhi, so meshes are read with Geometry Script and the soldier is skinned here
(linear blend skinning with the animation's bone transforms), as in WorldBuildSitePieces/airfield_candidates/B.
Read-only for every source asset. Run in a throwaway headless editor:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -nullrhi
    "-ExecCmds=py D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/icons/export_roof_grenade_icon_meshes.py"
    -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding
Out: Saved/FieldKits/RoofGrenade/IconMeshes/<name>.obj + export.txt. OBJ: metres, Blender axes (x, -y, z of Unreal).
"""
import os
import traceback

import unreal

OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()),
                   "FieldKits", "RoofGrenade", "IconMeshes")
PUMA = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Puma/Meshes"
TURRET = "/Game/RTS_Survival/Blueprints/Turrets/German/Light/PumaTurrets/NewPuma/Meshes/SK_Puma_Turret"
HULL = PUMA + "/SM_PumaHull"
WHEELS = PUMA + "/SK_Puma_Wheels"
LAUNCHER = ("/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/GrenadeRifle/"
            "SM_Ger_InfantryWeapon_GrenadeRifle")
GUNNER = "/Game/RTS_Survival/Blueprints/Turrets/EmbInfantryTurrets/German/Ger_EIT_RoofGrenadeLauncher"
FALLBACK_GUNNER = "/Game/RTS_Survival/Blueprints/Turrets/EmbInfantryTurrets/German/Ger_EIT_MG42_Scavenger"
AIM_ANIM = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/AnimLibrary/StarterAimingAnimations/Idle_Rifle_Ironsights"
GUN_SOCKET = "GunSocket"
LINES = []
gs_assets = unreal.GeometryScript_AssetUtils
gs_query = unreal.GeometryScript_MeshQueries
gs_bones = unreal.GeometryScript_BoneWeights
gs_mat = unreal.GeometryScript_Materials


def log(text):
    LINES.append(str(text))
    unreal.log("ROOFGRENADE_ICON " + str(text))
    with open(os.path.join(OUT, "export.txt"), "w", encoding="utf-8") as handle:
        handle.write("\n".join(LINES))


def pick(result, kind):
    """Python returns out-parameters as a tuple in no fixed order: take the first value of the wanted type."""
    values = result if isinstance(result, tuple) else (result,)
    for value in values:
        if kind is int and isinstance(value, bool):
            continue
        if isinstance(value, kind):
            return value
    raise TypeError("no %s in %r" % (kind, result))


def mesh_data(mesh):
    """Vertex positions by id, triangles (a, b, c, material id, uv triples)."""
    positions = unreal.GeometryScript_List.convert_vector_list_to_array(
        pick(gs_query.get_all_vertex_positions(mesh, False), unreal.GeometryScriptVectorList))
    triangle_ids = unreal.GeometryScript_List.convert_index_list_to_array(
        pick(gs_query.get_all_triangle_i_ds(mesh), unreal.GeometryScriptIndexList))
    triangles = []
    for triangle_id in triangle_ids:
        indices = pick(gs_query.get_triangle_indices(mesh, triangle_id), unreal.IntVector)
        material = pick(gs_mat.get_triangle_material_id(mesh, triangle_id), int)
        uvs = gs_query.get_triangle_u_vs(mesh, 0, triangle_id)
        uv_list = [value for value in uvs if isinstance(value, unreal.Vector2D)] if isinstance(uvs, tuple) else []
        if len(uv_list) != 3:
            uv_list = [unreal.Vector2D(0, 0)] * 3
        triangles.append((indices.x, indices.y, indices.z, material, uv_list))
    return positions, triangles


def write_obj(name, positions, triangles, material_names):
    path = os.path.join(OUT, name + ".obj")
    with open(path, "w", encoding="utf-8") as handle:
        handle.write("o %s\n" % name)
        for position in positions:
            handle.write("v %.5f %.5f %.5f\n" % (position.x / 100.0, -position.y / 100.0, position.z / 100.0))
        uv_index = 1
        current = None
        for a, b, c, material, uvs in sorted(triangles, key=lambda t: t[3]):
            if material != current:
                current = material
                label = material_names[material] if 0 <= material < len(material_names) else "slot%d" % material
                handle.write("usemtl %s\n" % label)
            # Mirrored Y: reverse the winding (a, c, b) so the normals stay outward.
            for uv in (uvs[0], uvs[2], uvs[1]):
                handle.write("vt %.5f %.5f\n" % (uv.x, 1.0 - uv.y))
            handle.write("f %d/%d %d/%d %d/%d\n" % (a + 1, uv_index, c + 1, uv_index + 2, b + 1, uv_index + 1))
            uv_index += 3
    log("wrote %s: %d verts %d tris materials %s" % (path, len(positions), len(triangles), material_names))


def material_names_static(static_mesh):
    return ["%d_%s" % (index, str(m.material_slot_name)) for index, m in enumerate(static_mesh.static_materials)]


def material_names_skeletal(skeletal_mesh):
    return ["%d_%s" % (index, str(m.material_slot_name)) for index, m in enumerate(skeletal_mesh.materials)]


def bounds_text(positions):
    xs = [p.x for p in positions]
    ys = [p.y for p in positions]
    zs = [p.z for p in positions]
    return "x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f" % (min(xs), max(xs), min(ys), max(ys), min(zs), max(zs))


def static_dynamic(static_mesh):
    mesh = unreal.DynamicMesh()
    options = unreal.GeometryScriptCopyMeshFromAssetOptions()
    options.apply_build_settings = True
    gs_assets.copy_mesh_from_static_mesh_v2(static_mesh, mesh, options, unreal.GeometryScriptMeshReadLOD(), False)
    return mesh


def skeletal_dynamic(skeletal_mesh):
    mesh = unreal.DynamicMesh()
    gs_assets.copy_mesh_from_skeletal_mesh(skeletal_mesh, mesh, unreal.GeometryScriptCopyMeshFromAssetOptions(),
                                           unreal.GeometryScriptMeshReadLOD())
    return mesh


def export_static(name, path, transform=None):
    static_mesh = unreal.load_asset(path)
    positions, triangles = mesh_data(static_dynamic(static_mesh))
    if transform is not None:
        positions = [transform.transform_location(position) for position in positions]
    log("%s %s sockets %s" % (name, bounds_text(positions), [
        (str(s.socket_name), s.relative_location) for s in static_mesh.get_sockets_by_tag("")]))
    write_obj(name, positions, triangles, material_names_static(static_mesh))


def export_skeletal(name, path):
    skeletal_mesh = unreal.load_asset(path)
    positions, triangles = mesh_data(skeletal_dynamic(skeletal_mesh))
    log("%s %s" % (name, bounds_text(positions)))
    write_obj(name, positions, triangles, material_names_skeletal(skeletal_mesh))


def get_gunner_parts():
    path = GUNNER if unreal.EditorAssetLibrary.does_asset_exist(GUNNER) else FALLBACK_GUNNER
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(unreal.load_asset(path)))
    soldier = cdo.get_editor_property("SoldierMesh")
    weapon = cdo.get_editor_property("WeaponMesh")
    log("gunner %s soldier %s weapon %s at %s %s" % (
        path, soldier.get_skeletal_mesh_asset().get_path_name(), weapon.static_mesh.get_path_name(),
        weapon.get_editor_property("relative_location"), weapon.get_editor_property("relative_rotation")))
    return soldier.get_skeletal_mesh_asset(), unreal.Transform(
        weapon.get_editor_property("relative_location"), weapon.get_editor_property("relative_rotation"),
        weapon.get_editor_property("relative_scale3d"))


def export_posed_soldier():
    skeletal_mesh, weapon_relative = get_gunner_parts()
    mesh = skeletal_dynamic(skeletal_mesh)
    bones = pick(gs_bones.get_all_bones_info(mesh), (list, unreal.Array))
    bone_names = {info.index: str(info.name) for info in bones}
    anim = unreal.load_asset(AIM_ANIM)
    evaluation = unreal.AnimPoseEvaluationOptions()
    evaluation.set_editor_property("optional_skeletal_mesh", skeletal_mesh)
    pose = pick(unreal.AnimPoseExtensions.get_anim_pose_at_time(anim, 0.0, evaluation), unreal.AnimPose)
    space = unreal.AnimPoseSpaces.WORLD
    matrices = {}
    for index, name in bone_names.items():
        matrices[index] = (unreal.AnimPoseExtensions.get_ref_bone_pose(pose, name, space),
                           unreal.AnimPoseExtensions.get_bone_pose(pose, name, space))
    positions, triangles = mesh_data(mesh)
    posed = []
    for vertex_id, position in enumerate(positions):
        weights = [w for w in pick(gs_bones.get_vertex_bone_weights(mesh, vertex_id), (list, unreal.Array))
                   if w.weight > 0.0]
        if not weights:
            posed.append(position)
            continue
        total = sum(w.weight for w in weights)
        moved = unreal.Vector(0.0, 0.0, 0.0)
        for weight in weights:
            reference, animated = matrices[weight.bone_index]
            moved = moved + animated.transform_location(reference.inverse_transform_location(position)) * (
                weight.weight / total)
        posed.append(moved)
    log("soldier ref %s posed %s" % (bounds_text(positions), bounds_text(posed)))
    write_obj("soldier", posed, triangles, material_names_skeletal(skeletal_mesh))

    socket = skeletal_mesh.find_socket(GUN_SOCKET)
    if socket is None:
        log("soldier has no %s" % GUN_SOCKET)
        return
    bone = str(socket.get_editor_property("bone_name"))
    bone_pose = unreal.AnimPoseExtensions.get_bone_pose(pose, bone, space)
    socket_local = unreal.Transform(socket.get_editor_property("relative_location"),
                                    socket.get_editor_property("relative_rotation"),
                                    socket.get_editor_property("relative_scale"))
    # Child * parent order: weapon relative to socket, socket relative to bone, bone in mesh space.
    launcher_transform = weapon_relative.multiply(socket_local).multiply(bone_pose)
    log("launcher in soldier space %s %s (socket on %s)" % (
        launcher_transform.translation, launcher_transform.rotation.rotator(), bone))
    export_static("launcher", LAUNCHER, launcher_transform)


def material_textures(material):
    """Instance texture overrides first (what the mesh shows), then the base material's own textures."""
    textures = []
    current = material
    while isinstance(current, unreal.MaterialInstance):
        for value in current.get_editor_property("texture_parameter_values"):
            texture = value.get_editor_property("parameter_value")
            if texture is not None and texture not in textures:
                textures.append(texture)
        current = current.get_editor_property("parent")
    if isinstance(current, unreal.Material):
        for texture in unreal.MaterialEditingLibrary.get_used_textures(current):
            if texture not in textures:
                textures.append(texture)
    return textures


def export_textures():
    """Every texture the parts' materials use, as PNG (source data) in IconMeshes/tex, for the Blender materials."""
    folder = os.path.join(OUT, "tex")
    os.makedirs(folder, exist_ok=True)
    parts = {"puma_turret": TURRET, "puma_hull": HULL, "puma_wheels": WHEELS, "launcher": LAUNCHER}
    soldier_mesh, _ = get_gunner_parts()
    parts["soldier"] = soldier_mesh.get_path_name()
    gunner_path = GUNNER if unreal.EditorAssetLibrary.does_asset_exist(GUNNER) else FALLBACK_GUNNER
    gunner_cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(unreal.load_asset(gunner_path)))
    soldier_overrides = list(gunner_cdo.get_editor_property("SoldierMesh").get_editor_property("override_materials"))
    for part, path in parts.items():
        mesh = unreal.load_asset(path)
        if isinstance(mesh, unreal.StaticMesh):
            materials = [m.material_interface for m in mesh.static_materials]
        else:
            materials = [m.material_interface for m in mesh.materials]
        if part == "soldier":
            materials = [override or base for override, base in
                         zip(soldier_overrides + [None] * len(materials), materials)]
        for slot, material in enumerate(materials):
            if material is None:
                continue
            textures = material_textures(material)
            for texture in textures:
                if not isinstance(texture, unreal.Texture2D):
                    continue
                file_name = os.path.join(folder, texture.get_name() + ".png")
                if not os.path.exists(file_name):
                    task = unreal.AssetExportTask()
                    task.object = texture
                    task.filename = file_name
                    task.automated = True
                    task.replace_identical = True
                    task.prompt = False
                    task.exporter = unreal.TextureExporterPNG()
                    unreal.Exporter.run_asset_export_task(task)
                log("tex %s slot %d %s -> %s (%s)" % (part, slot, material.get_name(), texture.get_name(),
                                                     os.path.exists(file_name)))


def run():
    os.makedirs(OUT, exist_ok=True)
    for name, function in (("turret", lambda: export_skeletal("puma_turret", TURRET)),
                           ("hull", lambda: export_static("puma_hull", HULL)),
                           ("wheels", lambda: export_skeletal("puma_wheels", WHEELS)),
                           ("launcher_alone", lambda: export_static("launcher_alone", LAUNCHER)),
                           ("soldier", export_posed_soldier),
                           ("textures", export_textures)):
        try:
            function()
        except Exception:  # noqa: BLE001 - keep exporting the other parts
            log("%s failed %s" % (name, traceback.format_exc()))
    log("DONE")


try:
    run()
finally:
    unreal.SystemLibrary.quit_editor()

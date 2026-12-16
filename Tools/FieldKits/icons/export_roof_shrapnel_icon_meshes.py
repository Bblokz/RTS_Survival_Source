"""Writes the game meshes of both roof shrapnel kit icons as OBJ for the Blender render (render_roof_shrapnel_icon.py):
the station of the compact kit (Ger_EIT_RoofShrapnel) and of the twin kit (Ger_EIT_TwinRoofShrapnel), each with its
gunner posed in the embedded gunner's aim pose, plus the roof mesh it stands on (Hetzer hull, King Tiger turret).

The stations are spawned (not read from the CDO): the twin's second barrel gets its mesh only in OnConstruction.
Spawning needs a rendering editor (under -nullrhi the viewport placement code divides by zero). Nothing is saved:
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate
    -NoLiveCoding "-ExecCmds=py D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/icons/export_roof_shrapnel_icon_meshes.py"
Out: Saved/FieldKits/RoofShrapnel/IconMeshes/<kit>_<part>.obj + export.txt. All parts are in the gunner actor's space
(the kit socket: the gunner's feet). OBJ: metres, Blender axes (x, -y, z of Unreal).
"""
import os
import traceback

import unreal

OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()),
                   "FieldKits", "RoofShrapnel", "IconMeshes")
GERMAN = "/Game/RTS_Survival/Blueprints/Turrets/EmbInfantryTurrets/German"
VEH = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle"
AIM_ANIM = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/AnimLibrary/StarterAimingAnimations/Idle_Rifle_Ironsights"
KITS = {
    # kit: (gunner Blueprint, roof mesh, kit socket on it)
    "compact": (GERMAN + "/Ger_EIT_RoofShrapnel", VEH + "/Ger_Light/Hetzer/Mesh/SM_Hetzer_Camo_Hull", "KitRoofShrapnel"),
    "twin": (GERMAN + "/Ger_EIT_TwinRoofShrapnel",
             "/Game/RTS_Survival/Blueprints/Turrets/German/Heavy/KingTiger/Meshes/_KingTiger_MainTurretMesh",
             "KitTwinRoofShrapnel"),
}
LINES = []
gs_assets = unreal.GeometryScript_AssetUtils
gs_query = unreal.GeometryScript_MeshQueries
gs_bones = unreal.GeometryScript_BoneWeights
gs_mat = unreal.GeometryScript_Materials


def log(text):
    LINES.append(str(text))
    unreal.log("ROOFSHRAPNEL_ICON " + str(text))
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
            # Mirrored Y: reverse the winding so the normals stay outward.
            for uv in (uvs[0], uvs[2], uvs[1]):
                handle.write("vt %.5f %.5f\n" % (uv.x, 1.0 - uv.y))
            handle.write("f %d/%d %d/%d %d/%d\n" % (a + 1, uv_index, c + 1, uv_index + 2, b + 1, uv_index + 1))
            uv_index += 3
    log("wrote %s: %d verts %d tris materials %s" % (name, len(positions), len(triangles), material_names))


def static_dynamic(static_mesh):
    mesh = unreal.DynamicMesh()
    options = unreal.GeometryScriptCopyMeshFromAssetOptions()
    options.apply_build_settings = True
    gs_assets.copy_mesh_from_static_mesh_v2(static_mesh, mesh, options, unreal.GeometryScriptMeshReadLOD(), False)
    return mesh


def material_label(index, material):
    return "%d_%s" % (index, material.get_name() if material else "none")


def material_textures(material):
    textures = []
    current = material
    while isinstance(current, unreal.MaterialInstance):
        for value in current.get_editor_property("texture_parameter_values"):
            texture = value.get_editor_property("parameter_value")
            if texture is not None:
                textures.append((str(value.get_editor_property("parameter_info").name), texture))
        current = current.get_editor_property("parent")
    if isinstance(current, unreal.Material):
        # Base materials without instance overrides: their own texture samples, named by the texture.
        for texture in unreal.MaterialEditingLibrary.get_used_textures(current):
            if texture is not None and texture not in [t for _, t in textures]:
                textures.append((texture.get_name(), texture))
    return textures


def export_texture(texture):
    folder = os.path.join(OUT, "tex")
    os.makedirs(folder, exist_ok=True)
    file_name = os.path.join(folder, texture.get_name() + ".png")
    if os.path.exists(file_name):
        return True
    task = unreal.AssetExportTask()
    task.object = texture
    task.filename = file_name
    task.automated = True
    task.replace_identical = True
    task.prompt = False
    task.exporter = unreal.TextureExporterPNG()
    try:
        unreal.Exporter.run_asset_export_task(task)
    except Exception:  # noqa: BLE001
        log("texture export failed %s" % texture.get_name())
    return os.path.exists(file_name)


def log_materials(name, materials):
    for index, material in enumerate(materials):
        if material is None:
            continue
        for parameter, texture in material_textures(material):
            if isinstance(texture, unreal.Texture2D):
                log("tex %s slot %d %s %s -> %s (%s)" % (name, index, material.get_name(), parameter,
                                                         texture.get_name(), export_texture(texture)))


def export_static_component(name, component, to_actor):
    static_mesh = component.static_mesh
    positions, triangles = mesh_data(static_dynamic(static_mesh))
    positions = [to_actor.transform_location(position) for position in positions]
    materials = [component.get_material(i) for i in range(component.get_num_materials())]
    log("%s mesh %s" % (name, static_mesh.get_name()))
    write_obj(name, positions, triangles, [material_label(i, m) for i, m in enumerate(materials)])
    log_materials(name, materials)


def export_posed_soldier(name, component, to_actor):
    skeletal_mesh = component.get_skeletal_mesh_asset()
    mesh = unreal.DynamicMesh()
    gs_assets.copy_mesh_from_skeletal_mesh(skeletal_mesh, mesh, unreal.GeometryScriptCopyMeshFromAssetOptions(),
                                           unreal.GeometryScriptMeshReadLOD())
    bones = pick(gs_bones.get_all_bones_info(mesh), (list, unreal.Array))
    anim = unreal.load_asset(AIM_ANIM)
    evaluation = unreal.AnimPoseEvaluationOptions()
    evaluation.set_editor_property("optional_skeletal_mesh", skeletal_mesh)
    pose = pick(unreal.AnimPoseExtensions.get_anim_pose_at_time(anim, 0.0, evaluation), unreal.AnimPose)
    space = unreal.AnimPoseSpaces.WORLD
    matrices = {info.index: (unreal.AnimPoseExtensions.get_ref_bone_pose(pose, str(info.name), space),
                             unreal.AnimPoseExtensions.get_bone_pose(pose, str(info.name), space)) for info in bones}
    positions, triangles = mesh_data(mesh)
    posed = []
    for vertex_id, position in enumerate(positions):
        weights = [w for w in pick(gs_bones.get_vertex_bone_weights(mesh, vertex_id), (list, unreal.Array))
                   if w.weight > 0.0]
        if not weights:
            posed.append(to_actor.transform_location(position))
            continue
        total = sum(w.weight for w in weights)
        moved = unreal.Vector(0.0, 0.0, 0.0)
        for weight in weights:
            reference, animated = matrices[weight.bone_index]
            moved = moved + animated.transform_location(reference.inverse_transform_location(position)) * (
                weight.weight / total)
        posed.append(to_actor.transform_location(moved))
    materials = [component.get_material(i) for i in range(component.get_num_materials())]
    log("%s skeletal %s" % (name, skeletal_mesh.get_name()))
    write_obj(name, posed, triangles, [material_label(i, m) for i, m in enumerate(materials)])
    log_materials(name, materials)


def export_roof(kit, roof_path, socket_name):
    static_mesh = unreal.load_asset(roof_path)
    socket = static_mesh.find_socket(socket_name)
    socket_transform = unreal.Transform(socket.get_editor_property("relative_location"),
                                        socket.get_editor_property("relative_rotation"),
                                        socket.get_editor_property("relative_scale"))
    # The gunner actor sits at the socket: mesh-local vertices into gunner space.
    to_gunner = socket_transform.inverse()
    positions, triangles = mesh_data(static_dynamic(static_mesh))
    positions = [to_gunner.transform_location(position) for position in positions]
    materials = [m.material_interface for m in static_mesh.static_materials]
    log("%s_roof %s socket %s scale %s" % (kit, static_mesh.get_name(), socket.get_editor_property("relative_location"),
                                           socket.get_editor_property("relative_scale")))
    write_obj(kit + "_roof", positions, triangles, [material_label(i, m) for i, m in enumerate(materials)])
    log_materials(kit + "_roof", materials)


def export_kit(kit, gunner_path, roof_path, socket_name):
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    gunner_class = unreal.EditorAssetLibrary.load_blueprint_class(gunner_path)
    gunner = actors.spawn_actor_from_class(gunner_class, unreal.Vector(0, 0, 60000), unreal.Rotator(0, 0, 0))
    try:
        to_actor_base = gunner.get_actor_transform().inverse()
        for component in gunner.get_components_by_class(unreal.StaticMeshComponent):
            parent = component.get_attach_parent()
            log("%s component %s mesh %s visible %s parent %s socket %s" % (
                kit, component.get_name(), component.static_mesh.get_name() if component.static_mesh else None,
                component.is_visible(), parent.get_name() if parent else None, component.get_attach_socket_name()))
            if component.static_mesh is None or not component.is_visible():
                continue
            to_actor = component.get_world_transform().multiply(to_actor_base)
            export_static_component("%s_%s" % (kit, component.get_name()), component, to_actor)
        for component in gunner.get_components_by_class(unreal.SkeletalMeshComponent):
            if component.get_skeletal_mesh_asset() is None:
                continue
            to_actor = component.get_world_transform().multiply(to_actor_base)
            export_posed_soldier("%s_soldier" % kit, component, to_actor)
        export_roof(kit, roof_path, socket_name)
    finally:
        actors.destroy_actor(gunner)


def run():
    os.makedirs(OUT, exist_ok=True)
    for kit, (gunner_path, roof_path, socket_name) in KITS.items():
        try:
            export_kit(kit, gunner_path, roof_path, socket_name)
        except Exception:  # noqa: BLE001 - keep exporting the other kit
            log("%s failed %s" % (kit, traceback.format_exc()))
    log("DONE")


try:
    run()
finally:
    unreal.SystemLibrary.quit_editor()

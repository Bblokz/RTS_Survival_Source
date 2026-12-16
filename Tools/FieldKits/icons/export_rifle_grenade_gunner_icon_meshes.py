"""Writes the game meshes of the Rifle-Grenade Gunner kit icon as OBJ for the Blender render
(render_rifle_grenade_gunner_icon.py): the kit's rifleman (Ger_EIT_RifleGrenadeGunner) posed at the moment the squad
volley fires (AN_RifleGrenade_HighAngleFire at 1.0 s: rifle raised about 55 degrees, the pose the gunner holds while
he lobs), his Schiessbecher Kar98k on his posed hand, and the Panzerjager I hull he stands on (its engine deck is part of the static hull; the StuG's is on its track mesh).

Reuses export_roof_shrapnel_icon_meshes.py's mesh helpers (its run() is left out). Spawning needs a rendering editor
(under -nullrhi the viewport placement code divides by zero). Nothing is saved:
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate
    -NoLiveCoding "-ExecCmds=py D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/icons/export_rifle_grenade_gunner_icon_meshes.py"
Out: Saved/FieldKits/RifleGrenadeGunner/IconMeshes/rifle_<part>.obj, export.txt and muzzle.txt (muzzle point and
rifle forward in gunner space, cm). All parts are in the gunner actor's space (the kit socket: the gunner's feet).
"""
import os
import traceback
from pathlib import Path

import unreal

HERE = Path(__file__).resolve().parent
_SOURCE = (HERE / "export_roof_shrapnel_icon_meshes.py").read_text(encoding="utf-8")
helpers = {"__name__": "roof_shrapnel_icon_export_helpers"}
exec(compile(_SOURCE[:_SOURCE.rindex("\ntry:\n    run()")], "export_roof_shrapnel_icon_meshes.py", "exec"),  # noqa: S102
     helpers)

OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()),
                   "FieldKits", "RifleGrenadeGunner", "IconMeshes")
helpers["OUT"] = OUT
GUNNER = "/Game/RTS_Survival/Blueprints/Turrets/EmbInfantryTurrets/German/Ger_EIT_RifleGrenadeGunner"
POSE_ANIM = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/RifleGrenade/AN_RifleGrenade_HighAngleFire"
POSE_SECONDS = 1.0
ROOF = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/PanzerJager1/Meshes/SM_PanzerJager_Hull"
SOCKET = "KitRifleGrenadeGunner"
MUZZLE = "BulletLaunch0"
log = helpers["log"]
pick = helpers["pick"]


def posed_bone_transforms(component):
    """Component-space transforms of every bone at the fire frame: name -> (reference, posed)."""
    skeletal_mesh = component.get_skeletal_mesh_asset()
    anim = unreal.load_asset(POSE_ANIM)
    evaluation = unreal.AnimPoseEvaluationOptions()
    evaluation.set_editor_property("optional_skeletal_mesh", skeletal_mesh)
    pose = pick(unreal.AnimPoseExtensions.get_anim_pose_at_time(anim, POSE_SECONDS, evaluation), unreal.AnimPose)
    space = unreal.AnimPoseSpaces.WORLD
    names = unreal.AnimPoseExtensions.get_bone_names(pose)
    return pose, {str(name): (unreal.AnimPoseExtensions.get_ref_bone_pose(pose, str(name), space),
                              unreal.AnimPoseExtensions.get_bone_pose(pose, str(name), space)) for name in names}


def export_soldier(component, to_actor):
    """Linear-blend skins the soldier at the fire frame (as the shrapnel export does at the aim pose)."""
    gs_assets, gs_bones = helpers["gs_assets"], helpers["gs_bones"]
    skeletal_mesh = component.get_skeletal_mesh_asset()
    mesh = unreal.DynamicMesh()
    gs_assets.copy_mesh_from_skeletal_mesh(skeletal_mesh, mesh, unreal.GeometryScriptCopyMeshFromAssetOptions(),
                                           unreal.GeometryScriptMeshReadLOD())
    bones = pick(gs_bones.get_all_bones_info(mesh), (list, unreal.Array))
    _, transforms = posed_bone_transforms(component)
    matrices = {info.index: transforms[str(info.name)] for info in bones}
    positions, triangles = helpers["mesh_data"](mesh)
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
    log("rifle_soldier skeletal %s pose %s at %.2f s" % (skeletal_mesh.get_name(), POSE_ANIM.split("/")[-1],
                                                         POSE_SECONDS))
    helpers["write_obj"]("rifle_soldier", posed, triangles,
                         [helpers["material_label"](i, m) for i, m in enumerate(materials)])
    helpers["log_materials"]("rifle_soldier", materials)
    return transforms


def posed_socket_to_component(component, socket_name, transforms):
    """The posed component-space transform of a skeletal socket or bone."""
    skeletal_mesh = component.get_skeletal_mesh_asset()
    socket = skeletal_mesh.find_socket(socket_name)
    if socket is not None:
        bone = str(socket.get_editor_property("bone_name"))
        local = unreal.Transform(socket.get_editor_property("relative_location"),
                                 socket.get_editor_property("relative_rotation"),
                                 socket.get_editor_property("relative_scale"))
        return local.multiply(transforms[bone][1]), "socket %s on %s" % (socket_name, bone)
    return transforms[socket_name][1], "bone %s" % socket_name


def export_rifle(weapon, soldier, soldier_to_actor, transforms):
    """The rifle rides on the soldier's posed hand: its relative transform on the posed attach socket."""
    socket_name = str(weapon.get_attach_socket_name())
    socket_to_component, how = posed_socket_to_component(soldier, socket_name, transforms)
    relative = unreal.Transform(weapon.get_editor_property("relative_location"),
                                weapon.get_editor_property("relative_rotation"),
                                weapon.get_editor_property("relative_scale3d"))
    to_actor = relative.multiply(socket_to_component).multiply(soldier_to_actor)
    log("rifle on %s relative %s" % (how, weapon.get_editor_property("relative_location")))
    helpers["export_static_component"]("rifle_WeaponMesh", weapon, to_actor)
    muzzle = weapon.static_mesh.find_socket(MUZZLE)
    muzzle_local = muzzle.get_editor_property("relative_location")
    point = to_actor.transform_location(muzzle_local)
    ahead = to_actor.transform_location(muzzle_local + unreal.Vector(100.0, 0.0, 0.0))
    with open(os.path.join(OUT, "muzzle.txt"), "w", encoding="utf-8") as handle:
        handle.write("%.2f %.2f %.2f %.2f %.2f %.2f\n" % (point.x, point.y, point.z, ahead.x, ahead.y, ahead.z))
    log("muzzle %s ahead %s" % (point, ahead))


def run():
    os.makedirs(OUT, exist_ok=True)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    gunner = actors.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(GUNNER),
                                           unreal.Vector(0, 0, 60000), unreal.Rotator(0, 0, 0))
    try:
        to_actor_base = gunner.get_actor_transform().inverse()
        soldier = [c for c in gunner.get_components_by_class(unreal.SkeletalMeshComponent)
                   if c.get_skeletal_mesh_asset() is not None][0]
        weapon = [c for c in gunner.get_components_by_class(unreal.StaticMeshComponent)
                  if c.get_name() == "WeaponMesh"][0]
        soldier_to_actor = soldier.get_world_transform().multiply(to_actor_base)
        transforms = export_soldier(soldier, soldier_to_actor)
        export_rifle(weapon, soldier, soldier_to_actor, transforms)
        helpers["export_roof"]("rifle", ROOF, SOCKET)
    except Exception:  # noqa: BLE001
        log("failed %s" % traceback.format_exc())
    finally:
        actors.destroy_actor(gunner)
    log("DONE")


try:
    run()
finally:
    unreal.SystemLibrary.quit_editor()

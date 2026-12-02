"""Ger_Berlin cemetery: swap the static wall pieces for the breach-wall Blueprints (cmt_wall_breach.py), in place.

Every CMT_Wall_* / CMT_GatePost_* / CMT_CornerPost_* StaticMeshActor (church kit meshes) is replaced by its
Blueprint with the same location, rotation, X scale, label and folder; the old actor is deleted. Idempotent: actors
that already are the Blueprints are skipped. Saves nothing; the caller rebuilds navigation and saves.
cmt_place.wall() spawns the Blueprints directly, so a full re-place gives the same result.
"""
import unreal

HOME = '/Game/RTS_Survival/Blueprints/Environment/Berlin/Cemetery'
BY_MESH = {
    'SM_Church_GraveWall_A': 'BP_CMT_11_GraveWall_A',
    'SM_Church_GraveWall_B': 'BP_CMT_12_GraveWall_B',
    'SM_Church_GatePost': 'BP_CMT_13_GatePost',
}
PREFIXES = ('CMT_Wall_', 'CMT_GatePost_', 'CMT_CornerPost_')


def swap():
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    classes = {mesh: unreal.load_asset(HOME + '/' + bp) for mesh, bp in BY_MESH.items()}
    done, skipped = [], []
    for actor in list(eas.get_all_level_actors()):
        label = actor.get_actor_label()
        if not label.startswith(PREFIXES):
            continue
        if not isinstance(actor, unreal.StaticMeshActor):
            skipped.append(label)
            continue
        mesh = actor.static_mesh_component.static_mesh
        bp = classes.get(mesh.get_name() if mesh else None)
        if bp is None:
            raise RuntimeError('%s: unexpected mesh %s' % (label, mesh))
        loc, rot, scale = actor.get_actor_location(), actor.get_actor_rotation(), actor.get_actor_scale3d()
        folder = actor.get_folder_path()
        new = eas.spawn_actor_from_object(bp, loc, rot)
        if new is None:
            raise RuntimeError('spawn failed for ' + label)
        new.set_actor_location(loc, False, False)
        new.set_actor_rotation(rot, False)
        new.set_actor_scale3d(scale)
        new.set_folder_path(folder)
        eas.destroy_actor(actor)
        new.set_actor_label(label)
        done.append(label)
    return dict(swapped=len(done), skipped=skipped)

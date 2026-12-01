"""Place the Director of Shield banners (layout F) on the Ger_Berlin Reichstag ruin.

Input: Saved/BerlinReichstagBanners/fit/fit_v5.json (fit_v4 + the turret banner moved to Tower_Mid back-right turret, yaw 45), written by banner_fit_blender.py (vertex-level fit against the kit
Assembly in Blender metres). Blender assembly -> BP-local UE cm is (x, -y, z) * 100; BP-local -> world uses the placed
POI_ReichstagRuin transform. Banner yaw in UE = ruin yaw - Blender yaw (the import mirrors Y).
Separate StaticMeshActors (RT_Banner_*, brackets attached), folder Mission/ReichstagBase, no collision, no nav effect,
no decals. Re-running deletes and re-places every RT_Banner* actor.
A copy of fit_v5.json is kept next to this file (banner_fit_v5.json). To rebuild it:
  Blender5 -b SM_RT_Kit.blend --python banner_fit_blender.py -- fit_v4.json '{"mid_z": 18.63, "low_z": 13.45, "low_s": 0.78, "low_off": [-4.2, 4.2], "turret": {"z": 31.0}}'
  Blender5 -b SM_RT_Kit.blend --python banner_fit_blender.py -- fit_t45.json '{..same.., "turret": {"cx": -35.3, "cy": -19.3, "z": 24.2, "yaw": 45}}'
  fit_v5 = fit_v4 with its "turret" entry taken from fit_t45 (fit_v4's turret = the Tower_Tall spot, for a revert). Run through UECP execute_python (send the code).
"""
import json
import unreal

FIT = 'D:/UE5Projects/RTS_Survival/Saved/BerlinReichstagBanners/fit/fit_v5.json'
DST = '/Game/RTS_Survival/Blueprints/Environment/Berlin/ReichstagRuin/Banners'
FOLDER = 'Mission/ReichstagBase'

def to_world(p):
    local = unreal.Vector(p[0] * 100.0, -p[1] * 100.0, p[2] * 100.0)
    return RT.transform_location(local)


def setup(actor, mesh):
    c = actor.static_mesh_component
    c.set_mobility(unreal.ComponentMobility.STATIC)
    c.set_static_mesh(mesh)
    c.set_collision_profile_name('NoCollision')
    c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    c.set_editor_property('generate_overlap_events', False)
    c.set_editor_property('can_ever_affect_navigation', False)
    c.set_editor_property('receives_decals', False)
    actor.set_folder_path(FOLDER)


NAMES = {
    'drape': ['Drape'],
    'portico': ['Portico_W2', 'Portico_W1', 'Portico_E1', 'Portico_E2'],
    'block_mid': ['BlockMid_W', 'BlockMid_E'],
    'block_low': ['BlockLow_W', 'BlockLow_E'],
    'turret': ['Turret'],
}


def place(fit_path=FIT, log=print):
    """Delete every RT_Banner* actor and place the layout from the fit JSON; returns {label: actor}."""
    global RT, RYAW
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actors = ea.get_all_level_actors()
    ruin = [a for a in actors if a.get_actor_label() == 'POI_ReichstagRuin'][0]
    RT = ruin.get_actor_transform()
    RYAW = RT.rotation.rotator().yaw
    for a in actors:
        if a.get_actor_label().startswith('RT_Banner'):
            ea.destroy_actor(a)
    fit = json.load(open(fit_path))
    bracket_mesh = unreal.load_asset(DST + '/SM_ShieldBanner_Bracket')
    placed = {}
    _place(ea, fit, bracket_mesh, placed, log)
    log('placed', len(placed))
    return placed


def _place(ea, fit, bracket_mesh, placed, log):
  for key, labels in NAMES.items():
    for b, label in zip(fit[key], labels):
        mesh = unreal.load_asset(f"{DST}/SM_ShieldBanner_{b['var']}")
        loc = to_world(b['rod'])
        rot = unreal.Rotator(roll=0.0, pitch=0.0, yaw=RYAW - b['yaw'])
        act = ea.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
        act.set_actor_label('RT_Banner_' + label)
        act.set_actor_scale3d(unreal.Vector(b['scale'], b['scale'], b['scale']))
        setup(act, mesh)
        for side, br in zip(('L', 'R'), b['brackets']):
            byaw = br.get('yaw', b['yaw'])
            ba = ea.spawn_actor_from_class(unreal.StaticMeshActor, to_world(br['pos']),
                                           unreal.Rotator(roll=0.0, pitch=0.0, yaw=RYAW - byaw))
            ba.set_actor_label(f'RT_BannerBracket_{label}_{side}')
            ba.set_actor_scale3d(unreal.Vector(1.0, br['len'], 1.0))
            setup(ba, bracket_mesh)
            ba.attach_to_actor(act, '', unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD,
                               unreal.AttachmentRule.KEEP_WORLD, False)
        placed[act.get_actor_label()] = act
        bb = act.get_actor_bounds(False)
        log(act.get_actor_label(), 'loc', [round(v) for v in (loc.x, loc.y, loc.z)], 'yaw', round(RYAW - b['yaw'], 2),
              's', b['scale'], 'bounds c', [round(v) for v in (bb[0].x, bb[0].y, bb[0].z)], 'ext', [round(v) for v in (bb[1].x, bb[1].y, bb[1].z)])


if not globals().get('NO_AUTORUN'):
    place()

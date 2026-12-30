"""Stills of the placed package on an own copy of Ger_Velbert (map_round.sh makes and deletes it): actors of placement.json in memory, nothing is saved.
-> V:/RR_Velbert/guns/ue/map_<name>.png      Env SHOTS = parts of names joined by +"""
import json
import os
import sys
import traceback

import unreal

sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain']
import vel_common as pc  # noqa: E402
import vel_pics  # noqa: E402

OUT, MAP = 'V:/RR_Velbert/guns/ue/', '/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Guns_Scratch'
SUB = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
WANT = [q for q in os.environ.get('SHOTS', '').split('+') if q]
S = dict(t=0, defer=None, done=False)
AT = {}


def say(m):
    unreal.log_warning('VELGUNS ' + m)


def swap(old, new, on):
    """Every section that wears the live or the trial material gets the one that is wanted. Gives back how many."""
    n = 0
    for a in AT.values():
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            for i, m in enumerate(c.get_materials() if c.static_mesh else []):
                if m in (old, new):
                    c.set_material(i, new if on else old)
                    n += 1
    return n


def build():
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(MAP)
    if not unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world().get_path_name().startswith(MAP):
        raise RuntimeError('the scratch map did not open')
    pc.load_layout()
    old = [a for a in SUB.get_all_level_actors() if a.get_actor_label().startswith(('STAND_guns', 'VEL_GUN_'))]
    for a in old:
        SUB.destroy_actor(a)
    data = json.load(open('V:/RR_Velbert/guns/placement.json'))['actors']
    for e in data:
        x, y = e['at'][:2]
        a = SUB.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(e['class'].rsplit('.', 1)[0]), unreal.Vector(x, y, pc.ground_z(x, y) + e.get('dz', 0)), unreal.Rotator(0, e.get('pitch', 0), e['yaw']))
        s = e['scale']
        a.set_actor_scale3d(unreal.Vector(*(s if isinstance(s, list) else [s] * 3)))
        AT[e['label'][8:]] = a
    say('%d stand-ins out, %d actors in' % (len(old), len(data)))
    if os.environ.get('VG_TRIAL'):                                                           # new meshes from the trial folder, in memory only
        for k, a in AT.items():
            for c in a.get_components_by_class(unreal.StaticMeshComponent):
                new = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Guns/Trial/' + c.static_mesh.get_name() if c.static_mesh else ''
                if new and unreal.EditorAssetLibrary.does_asset_exist(new):
                    c.set_static_mesh(unreal.load_asset(new))
                    say('TRIAL %s %s' % (k, new.rsplit('/', 1)[1]))
    if os.environ.get('VG_MATS'):                                                            # VG_MATS=Works: the maps of this atlas from the trial folder, for the shots new_*
        n = 'MI_VEL_GUN_' + os.environ['VG_MATS']
        new, old = [unreal.load_asset('/Game/RTS_Survival/Blueprints/Environment/Velbert/Guns/%s/%s' % (f, n)) for f in ('Trial', 'Materials')]
        S['swap'] = lambda on: swap(old, new, on)
        say('MATS %s: %d sections, trial %s' % (n, swap(old, new, False), bool(new)))
    bare = []
    for k, a in AT.items():
        parts = a.get_components_by_class(unreal.StaticMeshComponent)
        if not any(c.static_mesh for c in parts):
            bare.append(k + ' has no mesh')
        for c in parts:
            mats = [m.get_name() if m else 'none' for m in c.get_materials()] if c.static_mesh else []
            bare += ['%s %s %s' % (k, c.get_name(), m) for m in mats if m in ('none', 'WorldGridMaterial', 'DefaultMaterial')]
    say('PLACED %d of %d, without mesh or material: %s' % (len(AT), len(data), bare))
    jobs = []

    def shot(name, key, arm, pitch=57, up=100, state=None, dx=0, dy=0):
        if WANT and not any(q in name for q in WANT):
            return
        p = AT[key].get_actor_location()
        before = (lambda: AT[key].call_method('SetVelbertState', args=(state, True))) if state is not None else None
        jobs.append((OUT + 'map_' + name + '.png',) + vel_pics.orbit(p.x + dx, p.y + dy, p.z + up, arm, pitch, 0) + (before,))
    shot('bunker0', 'ControlBunker', 3000, state=0)
    shot('bunker1_near', 'ControlBunker', 1500, 45, 150, 1)
    shot('post0', 'ObservationPost', 3400, 50, 500, 0)
    shot('post1_hut', 'ObservationPost', 1000, 42, 120, 1, -300)
    for n in (1, 2, 3):
        shot('place%d_1' % n, 'GunPlace_%d' % n, 3000, state=1)
        shot('place%d_2' % n, 'GunPlace_%d' % n, 3000, state=2)
    shot('place1_pad', 'GunPlace_1', 1300, 48, 50, 1, 0, -900)
    shot('locator2', 'Locator_2', 1600, 50)
    shot('light1', 'Searchlight_1', 2400, 50, 100, None, 200, 200)
    shot('light2', 'Searchlight_2', 2400, 50, 100, None, 300, 400)
    shot('light3', 'Searchlight_3', 2400, 50, 100, None, 300, 300)
    shot('dump1', 'Dump1_CrateStack', 2200, 50)
    shot('dump3', 'Dump3_CrateStack', 2200, 50)
    shot('grave', 'Grave_Opened_1', 2800, 50)
    shot('grave_near', 'Grave_DudCookie_1', 1200, 45)
    shot('line', 'LinePost_Pole03', 3000, 50)
    shot('head1', 'SignShield_1', 3000, 50, 0, None, 300, 500)
    shot('head2', 'Line2_Pole02', 3000, 50, 0, None, 0, 0)
    shot('head3', 'SignWeight_2', 3000, 50, 0, None, 0, -400)
    shot('head4', 'SignShield_2', 3000, 50, 0, None, 200, 500)
    shot('dud_all', 'Grave_Dud1000_1', 3400, 55, 0, None, 700, 500)
    shot('dud_furrow', 'Grave_Dud1000_1', 1300, 50, 0)
    shot('dud_cookie', 'Grave_DudCookie_1', 1300, 50, 0)
    shot('dud_round', 'Grave_Dud500_1', 1300, 50, 0)
    shot('dud_sticks', 'Grave_DudSticks_1', 1300, 50, 0)
    shot('dud_usual', 'Grave_Dud1000_1', 5000, 57, 0, None, 700, 500)                          # as the player sees it: 45 to 50 m
    shot('dud_opened', 'Grave_Opened_1', 1300, 50, 0)
    if 'swap' in S:                                                                          # case heap and bag walls behind the first pad of place 2, live and trial maps
        for tag, on in (('old', False), ('new', True)):
            for arm, pitch in ((1500, 48), (4500, 57)):
                p = AT['GunPlace_2'].get_actor_location()
                jobs.append((OUT + 'map_stores_%s_%d.png' % (tag, arm // 100),) + vel_pics.orbit(p.x + 520, p.y - 680, p.z + 40, arm, pitch, 0)
                            + ((lambda on=on: (AT['GunPlace_2'].call_method('SetVelbertState', args=(1, True)), say('swapped %s %d' % (on, S['swap'](on))))),))
    say('%d pictures' % len(jobs))
    S['defer'] = vel_pics.start(jobs)


def tick(delta):
    S['t'] += delta
    if S['done'] or S.get('busy'):
        return
    S['busy'] = True
    try:
        if S['defer'] is None and S['t'] > 12:
            build()
        elif S['defer'] is not None and S['defer']():
            S['done'] = True
            say('finished')
            unreal.SystemLibrary.quit_editor()
    except Exception:  # noqa: BLE001
        say('ERROR ' + traceback.format_exc()[-900:])
        S['done'] = True
        unreal.SystemLibrary.quit_editor()
    finally:
        S['busy'] = False


unreal.register_slate_post_tick_callback(tick)

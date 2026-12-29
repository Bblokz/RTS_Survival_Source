"""Stills of the package in Unreal: Blueprints in memory over RTS_ToCopyMap (loaded, never saved), light rig 2, player's camera.
sh gpu.sh guns_pics.py pics [SHOTS=part+part]   -> V:/RR_Velbert/guns/ue/<name>.png"""
import copy
import math
import os
import sys
import traceback

import unreal

sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain']
import vel_light  # noqa: E402
import vel_pics  # noqa: E402

OUT, Z0 = 'V:/RR_Velbert/guns/ue/', 40000.0
VEL = '/Game/RTS_Survival/Blueprints/Environment/Velbert/'
SUB = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
WANT = [q for q in os.environ.get('SHOTS', '').split('+') if q]
S = dict(t=0, defer=None, done=False)
KEEP = []


def say(m):
    unreal.log_warning('VELGUNS ' + m)


def spawn(name, x, y, yaw=0.0, z=0.0):
    cls = unreal.EditorAssetLibrary.load_blueprint_class(VEL + 'Guns/BP_VEL_' + name)
    a = SUB.spawn_actor_from_class(cls, unreal.Vector(x, y, Z0 + z), unreal.Rotator(0, 0, yaw))
    KEEP.append(a)
    return a


def ground(x, y, n, m, base=[]):  # noqa: B006
    for i in range(-n, n + 1):
        for j in range(-m, m + 1):
            a = SUB.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x + 700 * i, y + 700 * j, Z0), unreal.Rotator(0, 0, 90 * ((i * 7 + j * 3) % 4)))
            a.set_actor_scale3d(unreal.Vector(7, 7, 1))
            c = a.static_mesh_component
            c.set_static_mesh(unreal.load_asset('/Engine/BasicShapes/Plane'))
            if not base:
                d = c.create_dynamic_material_instance(0, unreal.load_asset('/Game/RTS_Survival/Blueprints/Environment/Velbert/Guns/Materials/MI_VEL_GUN_Works'))
                d.set_texture_parameter_value('BC', unreal.load_asset(VEL + 'Terrain/Textures/T_VEL_Grass_D'))
                d.set_texture_parameter_value('N', unreal.load_asset(VEL + 'Terrain/Textures/T_VEL_Grass_N') or unreal.load_asset('/Engine/EngineMaterials/DefaultNormal'))
                d.set_scalar_parameter_value('GlassGlow', 0.0)
                base.append(d)
            c.set_material(0, base[0])


def state(a, s):
    a.call_method('SetVelbertState', args=(s, True))


def turn(x, y, yaw):
    a = math.radians(yaw)
    return x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a)


def build():
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level('/Game/RTS_Survival/Maps/ToCopy/RTS_ToCopyMap')
    vel_light.apply()
    day = copy.deepcopy(vel_light.PLAN)
    day['moon'].update(intensity_lux=6.0, color=[1.0, .96, .90])
    day['sky'].update(intensity=2.2, color=[1.0, .95, .86])
    jobs = []

    def job(name, at, arm, pitch=57, up=100, pre=()):
        if WANT and not any(q in name for q in WANT):
            return

        def before():
            vel_light.apply(day if name.startswith('day') else None)
            for a, s in pre:
                state(a, s)
        jobs.append((OUT + name + '.png',) + vel_pics.orbit(at[0], at[1], Z0 + up, arm, pitch, 0) + (before,))
    ground(0, 0, 4, 5)
    b = spawn('ControlBunker', 0, 0, 110)
    for k in range(4):
        spawn('GUN_CableDuct', *[100 * q for q in turn(-2.2, -7.4 - 3 * k, 110)], 110)
    for s in (0, 1):
        job('bunker%d_game' % s, (0, 0), 3000, pre=[(b, s)])
        job('bunker%d_near' % s, (-100, 0), 1500, 45, 150, [(b, s)])
    job('day_bunker', (-100, 0), 1500, 45, 150, [(b, 0)])
    ground(0, 12000, 4, 5)
    t = spawn('ObservationPost', 0, 12000, 10)
    for s in (0, 1):
        job('post%d_game' % s, (0, 12000), 3000, up=300, pre=[(t, s)])
        job('post%d_hut' % s, (-300, 12000), 1000, 42, 120, [(t, s)])
    job('post1_low', (0, 12000), 2800, 25, 800, [(t, 1)])
    job('day_post', (0, 12000), 1200, 40, 1650, [(t, 0)])
    for n in (1, 2, 3):
        y = 12000 + 12000 * n
        ground(0, y, 6, 7)
        g = spawn('GunPlace_%d' % n, 0, y)
        for s in (0, 1, 2):
            job('place%d_%d_game' % (n, s), (0, y), 3000, pre=[(g, s)])
        job('place%d_1_pad' % n, (0, y - 900), 1400, 48, 50, [(g, 1)])
        job('day_place%d' % n, (0, y), 3000, pre=[(g, 1)])
    ground(0, 62000, 6, 7)
    for name, x, y, yaw in (('GUN_Searchlight', 0, 0, 200), ('GUN_Locator', 0, -700, 200), ('GUN_GeneratorTruck', 0, 800, 235), ('GUN_ShellStack', -1500, -800, 0), ('GUN_CrateStack', -1500, -300, 0), ('GUN_TarpStack0', -1500, 200, 10),
                            ('GUN_TarpStack1', -1500, 700, -10), ('GUN_SignAmmo', -2000, -900, 0), ('GUN_SignDuds', -2000, -600, 0), ('GUN_SignPlace', -2000, -250, 0), ('GUN_SignBattery', -2000, 150, 0), ('GUN_SignShield', -2000, 500, 0),
                            ('GUN_SignLightsOut', -2000, 850, 0), ('GUN_Grave_Dud500', 1700, -1300, 0), ('GUN_Grave_Dud1000', 1700, -600, 0), ('GUN_Grave_DudCookie', 1700, 200, 0), ('GUN_Grave_DudSticks', 1700, 900, 0), ('GUN_Grave_Opened', 1700, 1500, 0),
                            ('GUN_WirePole0', 900, -1700, 90), ('GUN_WireSpan', 900, -1700, 90), ('GUN_WirePole1', 900, 300, 90)):
        spawn(name, x, 62000 + y, yaw)
    job('props_game', (0, 62000), 3000)
    job('props_machines', (0, 62000), 1700, 45)
    job('props_signs', (-1800, 62000), 1500, 45)
    job('props_grave', (1700, 62000), 1900, 48)
    job('day_props', (0, 62000), 2800, 50)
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

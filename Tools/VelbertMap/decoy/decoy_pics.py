"""Stills of the decoys in Unreal: placement.json's Blueprints in memory over RTS_ToCopyMap (loaded, never saved), light rig 2, player's camera.
REAL=1: placement.json in an own copy of Ger_Velbert instead (made and deleted by gpu.sh, stand-ins of this package taken out in memory, never saved), on the real ground under the map's own light.
gpu.sh decoy_pics.py   Env SHOTS = parts of names, joined by +. -> V:/RR_Velbert/decoy/ue/<name>.png"""
import copy
import json
import os
import sys
import traceback

import unreal

sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain', 'D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/decoy']
import vel_light  # noqa: E402
import vel_pics  # noqa: E402
import decoy_layout as DL  # noqa: E402

FOLDER = 'Decoy' + os.environ.get('DEC_SUFFIX', '')
OUT, Z0 = 'V:/RR_Velbert/decoy/ue/', 40000.0
HOME = '/Game/RTS_Survival/Blueprints/Environment/Velbert/'
SUB = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
WANT = [q for q in os.environ.get('SHOTS', '').split('+') if q]
S = dict(t=0, defer=None, done=False)
KEEP = []
REAL = os.environ.get('REAL') == '1'


def say(m):
    unreal.log_warning('DECOY ' + m)


def spawn(name, x, y, yaw=0.0):
    a = SUB.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(HOME + FOLDER + '/' + name), unreal.Vector(x, y, Z0), unreal.Rotator(0, 0, yaw))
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
                d = c.create_dynamic_material_instance(0, unreal.load_asset(HOME + FOLDER + '/Materials/MI_VEL_Decoy_Ground'))
                d.set_texture_parameter_value('BaseTex', unreal.load_asset(HOME + 'Terrain/Textures/T_VEL_Grass_D'))
                d.set_texture_parameter_value('NormalTex', unreal.load_asset('/Engine/EngineMaterials/DefaultNormal'))
                d.set_scalar_parameter_value('DitherAmount', 0.0)
                d.set_scalar_parameter_value('Wear', 1.27)
                base.append(d)
            c.set_material(0, base[0])


def real_map():
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level('/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Decoy_Scratch')      # own copy, made and deleted by gpu.sh
    mine = set()
    for a in SUB.get_all_level_actors():
        if a.get_actor_label().startswith(('STAND_decoy', 'VEL_DEC_')):
            mine.add(a)
    say('taken out in memory: %d, light faults %s' % (len(mine), vel_light.faults()))
    for a in mine:
        SUB.destroy_actor(a)
    act, at = {}, {}
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    for p in json.load(open('V:/RR_Velbert/decoy/placement.json'))['actors']:
        x, y, z = p['at']
        h = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(x, y, 6000), unreal.Vector(x, y, -3000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
        g = h.to_tuple()[4].z if h and h.to_tuple()[0] else None
        a = SUB.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(p['class'].split('.')[0].replace('/Decoy/', '/%s/' % FOLDER)), unreal.Vector(x, y, z if g is None else g), unreal.Rotator(0, 0, p['yaw']))
        say('PLACED %s z %s ground %s' % (p['label'], z, g))
        act[p['tags'][0]], at[p['tags'][0]] = a, (x, y, z if g is None else g)
    jobs = []

    base = {}
    SHEETS = [(HOME + FOLDER + '/Materials/MI_VEL_Decoy_Pool', 5.6)]

    def job(name, spot, arm, pitch=57, up=150, pre=(), power=1.0, reach=1200.0):
        if WANT and not any(q in name for q in WANT):
            return

        def before():
            for path, strength in SHEETS:                                              # in memory only, this script saves nothing
                unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(unreal.load_asset(path), 'Strength', strength * power)
            for a, s in pre:
                state(a, s)
                for c in a.get_components_by_class(unreal.PointLightComponent):      # power: tries another strength of the lamps
                    c.set_attenuation_radius(reach)
                    if c.intensity > 0:
                        c.set_intensity(base.setdefault(c.get_path_name(), c.intensity) * power)
        jobs.append((OUT + name + '.png',) + vel_pics.orbit(spot[0], spot[1], spot[2] + up, arm, pitch, 0) + (before,))
    for lie in (1, 2, 3):
        L, c = act['VEL_Lie_%d' % lie], at['VEL_Lie_%d' % lie]
        D = {n: act['VEL_Dummy_%d_%d' % (lie, n)] for n in (1, 2, 3, 4)}
        P = {n: at['VEL_Dummy_%d_%d' % (lie, n)] for n in D}
        start = [(L, 1), (D[1], 2), (D[2], 0), (D[3], 0), (D[4], 2)]
        lit, dark, burnt = [(L, 1)] + [(d, 2) for d in D.values()], [(L, 0)] + [(d, 1) for d in D.values()], [(L, 2)] + [(d, 3) for d in D.values()]
        job('real_lie%d_start' % lie, c, 11500, 55, 0, start)
        for q, pre in (('dark', dark), ('lit', lit)):                             # the pairs for measure.py: from 115 m and at the widest zoom of the game
            job('real_lie%d_%s' % (lie, q), c, 11500, 55, 0, pre)
            job('real_zoom%d_%s' % (lie, q), c, 5200, 57, 0, pre)
        job('real_lie%d_lit_r9' % lie, c, 11500, 55, 0, lit, 1.0, 900.0)              # the same lamps with 9 m reach
        job('real_zoom%d_lit_r9' % lie, c, 5200, 57, 0, lit, 1.0, 900.0)
        for q in (.8, 1.3):
            job('real_lie%d_lit_x%02d' % (lie, q * 10), c, 11500, 55, 0, lit, q)
            job('real_zoom%d_lit_x%02d' % (lie, q * 10), c, 5200, 57, 0, lit, q)
        for n in D:
            job('real_d%d%d_lit' % (lie, n), P[n], 5200 if n < 4 else 6000, 57, 300 if n < 4 else 700, lit)
        if lie == 1:
            for n in (1, 2, 4):
                job('real_d%d%d_near' % (lie, n), P[n], 2600 if n < 4 else 3600, 38, 350 if n < 4 else 900, lit)
            job('real_d14_dark', P[4], 3600, 38, 900, dark)
        job('real_d%d_switch' % lie, (c[0] + 700, c[1], c[2]), 3000, 50, 150, lit)
        if lie == 2:
            job('real_trestle_play', (4100, 4965, 900), 5200, 57, 0, lit)
            job('real_trestle_near', (4100, 4965, 900), 2200, 40, -100, lit)
        job('real_lie%d_burnt' % lie, c, 11500, 55, 0, burnt)
        for n in D:
            if lie == 1 or n == 4:
                job('real_d%d%d_burnt' % (lie, n), P[n], 5200 if n < 4 else 6000, 57, 200, burnt)
    o, c = act['VEL_OpeningLamp'], at['VEL_OpeningLamp']
    job('real_lamp_film', c, 2000, 18, 350, [(o, 1)])
    job('real_lamp_play', c, 3000, 57, 150, [(o, 1)])
    job('real_lamp_near', c, 750, 10, 480, [(o, 1)])
    say('%d pictures' % len(jobs))
    S['defer'] = vel_pics.start(jobs)


def state(a, s):
    a.call_method('SetVelbertState', args=(s, True))


def build():
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level('/Game/RTS_Survival/Maps/ToCopy/RTS_ToCopyMap')
    vel_light.apply()
    say('light faults %s' % vel_light.faults())
    day = copy.deepcopy(vel_light.PLAN)
    day['moon'].update(intensity_lux=6.0, color=[1.0, .96, .90])
    day['sky'].update(intensity=2.2, color=[1.0, .95, .86])
    jobs = []

    def job(name, at, arm, pitch=57, up=150, pre=()):
        if WANT and not any(q in name for q in WANT):
            return

        def before():
            vel_light.apply(day if name.startswith('day') else None)
            for path, strength in SHEETS:                                              # in memory only, this script saves nothing
                unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(unreal.load_asset(path), 'Strength', strength * power)
            for a, s in pre:
                state(a, s)
        jobs.append((OUT + name + '.png',) + vel_pics.orbit(at[0], at[1], Z0 + up, arm, pitch, 0) + (before,))
    for lie in (1, 2, 3):
        cx, cy = 0.0, (lie - 2) * 24000.0
        if WANT and not any(('lie%d' % lie) in q or q.startswith(('d%d' % lie, 'day%d' % lie)) for q in WANT):
            continue
        ground(cx, cy, 9, 13)
        L = spawn('BP_VEL_Lie_%d' % lie, cx, cy)
        D = {}
        for n in (1, 2, 3, 4):
            p = DL.plot(lie, n)['local']
            D[n] = spawn('BP_VEL_Dummy_%d_%d' % (lie, n), cx + p[0], cy + p[1])
        lit, dark, burnt = [(L, 1)] + [(d, 2) for d in D.values()], [(L, 0)] + [(d, 1) for d in D.values()], [(L, 2)] + [(d, 3) for d in D.values()]
        start = [(L, 1), (D[1], 2), (D[2], 0), (D[3], 0), (D[4], 2)]
        job('lie%d_start' % lie, (cx, cy), 11500, 55, 0, start)
        job('lie%d_lit' % lie, (cx, cy), 11500, 55, 0, lit)
        at = {n: (cx + DL.plot(lie, n)['local'][0], cy + DL.plot(lie, n)['local'][1]) for n in D}
        for n in D:
            job('d%d%d_lit' % (lie, n), at[n], 5200 if n < 4 else 6000, 57, 300 if n < 4 else 700)
            if lie == 1:
                job('d%d%d_near' % (lie, n), at[n], 2600 if n < 4 else 3600, 38, 350 if n < 4 else 900)
        job('d%d_switch' % lie, (cx + 700, cy), 3000, 50, 150)
        job('lie%d_dark' % lie, (cx, cy), 11500, 55, 0, dark)
        job('lie%d_burnt' % lie, (cx, cy), 11500, 55, 0, burnt)
        for n in D:
            if lie == 1 or n == 4:
                job('d%d%d_burnt' % (lie, n), at[n], 5200 if n < 4 else 6000, 57, 200, burnt)
        if lie == 1:
            for n in (1, 4):
                job('day%d%d' % (lie, n), at[n], 5200 if n < 4 else 6000, 50, 400, lit)
    if not WANT or any('lamp' in q for q in WANT):
        ground(-20000, 0, 5, 6)
        o = spawn('BP_VEL_OpeningLamp', -20000, 0)
        job('lamp_film', (-20000, 0), 2000, 18, 350, [(o, 1)])
        job('lamp_play', (-20000, 0), 3000, 57, 150, [(o, 1)])
        job('lamp_near', (-20000, 100), 750, 10, 480, [(o, 1)])
    say('%d pictures' % len(jobs))
    S['defer'] = vel_pics.start(jobs)


def tick(delta):
    S['t'] += delta
    if S['done'] or S.get('busy'):
        return
    S['busy'] = True
    try:
        if S['defer'] is None and S['t'] > 12:
            real_map() if REAL else build()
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

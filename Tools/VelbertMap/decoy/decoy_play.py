"""The decoys in play on RTS_ToCopySmall (in memory, never saved).
KIND=ue  MODE=logic: states, instant, repeated, wrong number, before BeginPlay, damage, death, checkpoint after death, holes, navigation -> V:/RR_Velbert/decoy/test/result.json
KIND=gpu MODE=film:  raising, lighting, the burning gasometer and a hall, the falling lie -> V:/RR_Velbert/decoy/ue/play_*.png
         with REAL=1 on an own copy of Ger_Velbert (gpu.sh makes and deletes it): the fires and the painted craters on the real ground -> ue/fire_*.png; every fire picture twice, FireSoft 0 and 1"""
import json
import math
import os
import sys
import traceback

import unreal

sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain', 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain', 'D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/decoy']
import decoy_layout as DL  # noqa: E402
FILM = os.environ.get('MODE', 'logic') == 'film'
REAL = FILM and os.environ.get('REAL') == '1'
if FILM:
    import vel_light  # noqa: E402
else:
    import warsaw_common  # noqa: E402
    warsaw_common.without_graphics()
HOME = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Decoy' + os.environ.get('DEC_SUFFIX', '') + '/'
LIE_Y = float(os.environ.get('LIE_Y', '24000'))
OUT, V, GS = 'V:/RR_Velbert/decoy/', unreal.Vector, unreal.GameplayStatics
os.makedirs(OUT + 'test', exist_ok=True)
os.makedirs(OUT + 'ue', exist_ok=True)
S = dict(phase='load', t=0.0, mark=0.0, busy=False, step=0, results=[], a={}, shots=[], did=set())
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
SPOT = {'D14': (0, 0), 'D11': (0, -6000), 'D12': (0, 6000), 'D23': (-4500, -6000), 'D24': (-5000, 3000), 'D31': (4500, 6500), 'D13': (4500, -6500), 'LAMP': (-7500, 0)}
if FILM:
    SPOT = {'D14': (3000, 0), 'D11': (3000, -9000), 'LIE': (-3000, 0)}


def log(m):
    unreal.log_warning('DECOY ' + m)


def check(name, ok, info=''):
    S['results'].append((name, bool(ok), str(info)))
    log('%s %s %s' % ('PASS' if ok else 'FAIL', name, info))


def ground(w, x, y):
    h = unreal.SystemLibrary.line_trace_single(w, V(x, y, 20000), V(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return h.to_tuple()[4].z if h and h.to_tuple()[0] else 0.0


def path(k):
    return HOME + ('BP_VEL_OpeningLamp' if k == 'LAMP' else 'BP_VEL_Lie_1' if k == 'LIE' else 'BP_VEL_Dummy_%s_%s' % (k[1], k[2]))


def place_real():
    """The actors of placement.json from the trial folder, instead of those the map has."""
    sub, w = unreal.get_editor_subsystem(unreal.EditorActorSubsystem), ues.get_editor_world()
    plan = json.load(open(OUT + 'placement.json'))['actors']
    names, tags = {p['class'].rsplit('.', 1)[1] for p in plan}, {p['tags'][0] for p in plan}
    old = [a for a in sub.get_all_level_actors() if a.get_actor_label().startswith(('STAND_decoy', 'VEL_DEC_')) or a.get_class().get_name() in names or tags & {str(t) for t in a.get_editor_property('tags')}]
    log('taken out in memory: %d' % len(old))
    for a in old:
        sub.destroy_actor(a)
    for p in plan:
        x, y, z = p['at']
        h = unreal.SystemLibrary.line_trace_single(w, V(x, y, 6000), V(x, y, -3000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
        z = h.to_tuple()[4].z if h and h.to_tuple()[0] else z
        a = sub.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(p['class'].split('.')[0].replace('/Decoy/', '/Decoy%s/' % os.environ.get('DEC_SUFFIX', ''))), V(x, y, z), unreal.Rotator(0, 0, p['yaw']))
        a.set_editor_property('tags', ['T_' + p['tags'][0]])
    c = sub.spawn_actor_from_class(unreal.CameraActor, V(0, 0, 9000))
    c.set_editor_property('tags', ['T_CAM'])


def place():
    if REAL:
        return place_real()
    sub, w = unreal.get_editor_subsystem(unreal.EditorActorSubsystem), ues.get_editor_world()
    for k, (x, y) in SPOT.items():
        a = sub.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(path(k)), V(x, y, ground(w, x, y)), unreal.Rotator(0, 0, 0))
        a.set_editor_property('tags', ['T_' + k])
    if not FILM:
        a = sub.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(HOME + 'BP_VEL_Lie_1'), V(0, LIE_Y, ground(w, 0, LIE_Y)), unreal.Rotator(0, 0, 0))
        a.set_editor_property('tags', ['T_LIE'])
    else:
        vel_light.apply()
        c = sub.spawn_actor_from_class(unreal.CameraActor, V(0, 0, 4000))
        c.set_editor_property('tags', ['T_CAM'])


state = lambda a: a.call_method('GetVelbertState')  # noqa: E731


def setst(a, s, inst):
    a.call_method('SetVelbertState', args=(s, inst))


def part(a, n):
    return next(c for c in a.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == n)


vis = lambda a, n: part(a, n).is_visible()  # noqa: E731


def look(a):
    return vis(a, 'PlotMesh'), vis(a, 'StaticMesh'), vis(a, 'BurntMesh')


def solid(a, n='StaticMesh'):
    return part(a, n).get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION


def lights(a):
    return sum(1 for c in a.get_components_by_class(unreal.PointLightComponent) if c.is_visible() and c.intensity > 0)


def damage(a, x):
    h = a.get_editor_property('health')
    GS.apply_damage(a, x, None, None, unreal.DamageType)
    return h, a.get_editor_property('health')


def on_nav(w, p):
    r = unreal.NavigationSystemV1.project_point_to_navigation(w, p, None, None, V(25, 25, 120))
    return bool(r[0]) if isinstance(r, tuple) else r is not None and r is not False


def hits(a):
    m, h, t, area, missed = part(a, 'StaticMesh'), a.get_component_by_class(unreal.WallHoleDamageComponent), a.get_actor_transform(), 0.0, 0
    aims = list(a.get_editor_property('aim_offset_points'))
    for i, p in enumerate(aims):
        goal = t.transform_location(p)
        start = goal + V(-3000, 300 * (i - 1), 250)
        d = (goal - start).normal()
        got = m.line_trace_component(start, start + d * 6000, False, False, False)
        if not got:
            missed += 1
            continue
        area += h.debug_fire_test_hit(got[0], d, 88.0)
    return h.get_hole_count(), missed, area, [m.get_material(i).get_name() for i in range(m.get_num_materials())]


def spawn_late(w, cls, where, before):
    g = unreal.get_default_object(GS)
    a = g.call_method('BeginDeferredActorSpawnFromClass', args=(w, cls, where, unreal.SpawnActorCollisionHandlingMethod.ALWAYS_SPAWN, None))
    before(a)
    return g.call_method('FinishSpawningActor', args=(a, where)) or a


PLOT, UP, DOWN = (True, False, False), (False, True, False), (False, False, True)


def logic(w, el):
    A, k = S['a'], S['step']

    def nxt():
        S['step'], S['mark'] = k + 1, S['t']
    if k == 0:
        for t, a in A.items():
            check('interface ' + t, unreal.SystemLibrary.does_implement_interface(a, unreal.VelbertStateful) and state(a) == 0, state(a))
        d = A['D11']
        check('plot look', look(d) == PLOT and not solid(d) and lights(d) == 0, look(d))
        h0, h1 = damage(d, 999999.0)
        check('plot takes no damage', h0 == h1 and state(d) == 0, (h0, h1))
        setst(d, 1, False)
        check('raise starts', state(d) == 1 and vis(d, 'StaticMesh') and vis(d, 'PlotMesh') and solid(d), look(d))
        setst(A['D12'], 2, True)
        check('instant lit', look(A['D12']) == UP and lights(A['D12']) == 1 and solid(A['D12']), (look(A['D12']), lights(A['D12'])))
        setst(A['D31'], 3, True)
        check('instant burnt', look(A['D31']) == DOWN and A['D31'].get_is_burnt_down() and not solid(A['D31']) and lights(A['D31']) == 0, look(A['D31']))
        setst(A['D23'], 9, False)
        check('wrong number refused', state(A['D23']) == 0)
        setst(A['D13'], 1, True)
        setst(A['D13'], 2, False)
        setst(A['D24'], 2, True)
        setst(A['D14'], 2, True)
        setst(A['LAMP'], 1, False)
        setst(A['LIE'], 1, False)
        check('lie lights', state(A['LIE']) == 1 and not A['LIE'].get_is_at_rest())
        nxt()
    elif k == 1 and el > 9:
        d = A['D11']
        check('raised', look(d) == UP and state(d) == 1 and lights(d) == 0, look(d))
        check('lamps on after the switch', lights(A['D13']) == 1)
        check('lie lit and at rest', A['LIE'].get_is_at_rest() and lights(A['LIE']) == 4, lights(A['LIE']))
        check('opening lamp lit', lights(A['LAMP']) == 1)
        setst(A['LAMP'], 2, False)
        check('opening lamp gone', not vis(A['LAMP'], 'PoleMesh') and not vis(A['LAMP'], 'SwingMesh') and lights(A['LAMP']) == 0)
        for t in ('D11', 'D12', 'D13', 'D14'):
            n, missed, area, mats = hits(A[t])
            check('holes ' + t, n > 0 and missed == 0 and any('WallHoles' in q for q in mats), '%d holes, %d missed, %.2f m2, %s' % (n, missed, area, sum('WallHoles' in q for q in mats)))
        h0, h1 = damage(d, 500.0)
        check('takes damage', abs(h0 - h1 - 500) < 1 and state(d) == 1, (h0, h1))
        damage(d, 99999.0)
        check('burns at no health', state(d) == 3 and not d.get_is_burnt_down() and vis(d, 'StaticMesh') and not solid(d), look(d))
        setst(d, 3, False)
        check('mission repeats 3: nothing', not d.get_is_burnt_down())
        setst(A['D14'], 3, False)
        check('gasometer set on fire by the mission', state(A['D14']) == 3 and not A['D14'].get_is_burnt_down())
        setst(A['LIE'], 2, False)
        check('lie falls', state(A['LIE']) == 2 and not A['LIE'].get_is_at_rest())
        nxt()
    elif k == 2 and el > 17:
        check('hall burnt down', A['D11'].get_is_burnt_down() or look(A['D11']) == DOWN, look(A['D11']))
        check('gasometer still burns', not A['D14'].get_is_burnt_down() and vis(A['D14'], 'StaticMesh'))
        check('lie fallen', A['LIE'].get_is_at_rest() and lights(A['LIE']) == 0 and vis(A['LIE'], 'FallenPart8') and not vis(A['LIE'], 'Part8') and vis(A['LIE'], 'Part0'))
        d = A['D11']
        setst(d, 2, True)
        holes = d.get_component_by_class(unreal.WallHoleDamageComponent).get_hole_count()
        check('checkpoint raises it again', look(d) == UP and state(d) == 2 and solid(d) and lights(d) == 1 and holes == 0 and d.get_editor_property('health') == 2500, (look(d), holes, d.get_editor_property('health')))
        damage(d, 400.0)
        check('and it can be hurt', d.get_editor_property('health') == 2100, d.get_editor_property('health'))
        damage(d, 9999.0)
        check('and burn again', state(d) == 3 and not d.get_is_burnt_down())
        setst(A['LIE'], 0, True)
        check('checkpoint: lie dark again', A['LIE'].get_is_at_rest() and vis(A['LIE'], 'Part8') and not vis(A['LIE'], 'FallenPart8') and lights(A['LIE']) == 0)
        blocked = total = known = 0
        for t, a in A.items():
            z = a.get_actor_location().z + 20
            for b in a.get_components_by_class(unreal.BoxComponent):
                if b.get_editor_property('can_ever_affect_navigation'):
                    c, e, total = b.get_world_location(), b.get_scaled_box_extent(), total + 1
                    near = any(on_nav(w, V(c.x + i * (e.x + 400), c.y + j * (e.y + 400), z)) for i in (-1, 0, 1) for j in (-1, 0, 1) if i or j)
                    inside = any(on_nav(w, V(c.x + i * e.x * .7, c.y + j * e.y * .7, z)) for i in (-1, 0, 1) for j in (-1, 0, 1))
                    known, blocked = known + near, blocked + (near and not inside)
                    if inside or not near:
                        log('NAV %s box %s near %s inside %s' % (t, b.get_name(), near, inside))
        check('nav boxes cut the navmesh', blocked == total == 18, '%d of %d, %d with open ground beside them' % (blocked, total, known))
        x, y = SPOT['D11']
        check('free ground beside a hall is on the navmesh', on_nav(w, V(x - 1500, y, ground(w, x - 1500, y) + 20)))
        cls = unreal.load_class(None, HOME + 'BP_VEL_Dummy_1_4.BP_VEL_Dummy_1_4_C')
        e = spawn_late(w, cls, unreal.Transform(V(9000, 0, 200), unreal.Rotator(0, 0, 0), V(1, 1, 1)), lambda n: setst(n, 3, False))
        check('state before BeginPlay', state(e) == 3 and look(e) == DOWN and e.get_is_burnt_down(), look(e))
        nxt()
    elif k == 3 and el > 14:
        check('gasometer burnt down', look(A['D14']) == DOWN and state(A['D14']) == 3, look(A['D14']))
        nxt()
        r = S['results']
        json.dump(r, open(OUT + 'test/result.json', 'w'), indent=1)
        log('RESULT %d of %d passed; failed: %s' % (sum(q[1] for q in r), len(r), [q[0] for q in r if not q[1]]))
        end()


def end():
    S['phase'] = 'done'
    unreal.SystemLibrary.quit_editor()


def film_real(w):
    A = S['a']
    for c in ('ShowFlag.PostProcessMaterial 0', 'r.ScreenPercentage 100'):
        unreal.SystemLibrary.execute_console_command(w, c)
    S['cam'].root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    pool = unreal.load_asset(HOME + 'Materials/MI_VEL_Decoy_Pool')

    def soft(v):
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(pool, 'FireSoft', v)          # in memory, never saved
    at = lambda t: (A[t].get_actor_location().x, A[t].get_actor_location().y)                                    # noqa: E731
    plan = [(1.0, 'do', lambda: [setst(A['VEL_Lie_%d' % n], 0, True) for n in (1, 2, 3)] + [setst(a, 1, True) for t, a in A.items() if 'Dummy' in t])]
    for n in (1, 2, 3):                                                              # the dark state, for measure.py (names as in decoy_pics.py)
        plan += [(1.0 + n * 2, 'shot', '!real_lie%d_dark' % n, at('VEL_Lie_%d' % n), 11500, 0), (2.0 + n * 2, 'shot', '!real_zoom%d_dark' % n, at('VEL_Lie_%d' % n), 5200, 0)]
    plan += [(9.0, 'shot', '!dark_bulbs_1', (-813, -8826), 1500, 0), (10.0, 'shot', '!dark_tin_1', (-2006, -12222), 2600, 200)]
    plan += [(11.0, 'do', lambda: [setst(A['VEL_Lie_%d' % n], 1, True) for n in (1, 2, 3)] + [setst(a, 2, True) for t, a in A.items() if 'Dummy' in t])]
    c3 = at('VEL_Lie_3')
    import lie_craters
    for i, (east, north) in enumerate(lie_craters.at(3)):
        plan.append((14.0 + i, 'shot', '!crater_%d' % i, (c3[0] + north * 100, c3[1] + east * 100), 2600, 0))
    plan.append((21.5, 'shot', '!crater_zoom', c3, 5200, 0))
    # the first second after the switch and after the first shell: no grey stand-in (critic 3, point 10)
    def lit_again():
        for t in ('VEL_Lie_1', 'VEL_Dummy_1_1', 'VEL_Dummy_1_2'):
            setst(A[t], 2 if 'Dummy' in t else 1, False)
    plan += [(22.2, 'do', lambda: [setst(A[t], 1 if 'Dummy' in t else 0, True) for t in ('VEL_Lie_1', 'VEL_Dummy_1_1', 'VEL_Dummy_1_2')]), (23.4, 'do', lit_again)]
    plan += [(23.45 + .19 * i, 'shot', '!first_switch_%d' % i, at('VEL_Dummy_1_2'), 3600, 100) for i in range(5)]
    plan += [(25.4, 'do', lambda: log('HOLES %s' % (hits(A['VEL_Dummy_1_2']),)))]
    plan += [(25.45 + .19 * i, 'shot', '!first_hit_%d' % i, at('VEL_Dummy_1_2'), 3600, 100) for i in range(5)] + [(28.0, 'shot', '!first_hit_late', at('VEL_Dummy_1_2'), 3600, 100)]
    plan += [(29.0, 'do', lambda: (setst(A['VEL_Dummy_1_1'], 3, False), setst(A['VEL_Dummy_1_4'], 3, False)))]
    for t in (5, 8, 11, 12):
        for v in (0, 1):
            plan += [(29.0 + t + v * .6 - .3, 'do', lambda v=v: soft(v)), (29.0 + t + v * .6, 'shot', '!fire_hall_%02d_%s' % (t, 'soft' if v else 'old'), at('VEL_Dummy_1_1'), 5200, 240)]
    for t in (14, 18, 22):
        for v in (0, 1):
            plan += [(29.0 + t + v * .6 - .3, 'do', lambda v=v: soft(v)), (29.0 + t + v * .6, 'shot', '!fire_gas_%02d_%s' % (t, 'soft' if v else 'old'), at('VEL_Dummy_1_4'), 5000, 400)]
    plan += [(29.0 + 16, 'shot', '!fire_lie', at('VEL_Lie_1'), 8000, 0)]
    S['plan'] = sorted(plan, key=lambda q: q[0])
    S['step'], S['t0'] = 1, GS.get_time_seconds(w)


def film(w, el):
    A = S['a']
    if S['step'] == 0 and REAL:
        return film_real(w)
    if S['step'] == 0:
        for c in ('ShowFlag.PostProcessMaterial 0', 'r.ScreenPercentage 100'):
            unreal.SystemLibrary.execute_console_command(w, c)
        S['cam'].root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        g, h, l_ = SPOT['D14'], SPOT['D11'], SPOT['LIE']
        S['plan'] = [(1.0, 'do', lambda: (setst(A['LIE'], 1, True), setst(A['D11'], 1, False)))]
        r = (h[0] - 9000, h[1])                                                     # which flames can be seen, and how big they are: left to right, 8 m apart

        def row():
            E = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/'
            for i, (n, q) in enumerate(((HOME + 'Effects/NS_VEL_Decoy_FlamesHall', 1), (HOME + 'Effects/NS_VEL_Decoy_FlamesDrum', 1), (HOME + 'Effects/NS_VEL_Decoy_FlamesDrum', 2), (E + 'LivingCity/Atmosphere/NS_WAR_ATM_Flames', 1))):
                x, y = r[0], r[1] + (i - 1.5) * 800
                unreal.NiagaraFunctionLibrary.spawn_system_at_location(w, unreal.load_asset(n), V(x, y, ground(w, x, y) + 20), unreal.Rotator(0, 0, 0), V(q, q, q))
        S['plan'].insert(0, (0.5, 'do', row))
        S['plan'] += [(1.0 + t, 'shot', 'raise_%02d' % t, h, 5200, 240) for t in (2, 4, 6)] + [(8.5, 'shot', 'fx_row', r, 3000, 200)]
        S['plan'] += [(10.0, 'do', lambda: setst(A['D11'], 2, False)), (12.5, 'shot', 'hall_lit', h, 5200, 240), (13.0, 'do', lambda: setst(A['D11'], 3, False))]
        S['plan'] += [(13.0 + t, 'shot', 'hall_burn_%02d' % t, h, 5200, 240) for t in (2, 5, 8, 10, 11, 12, 13, 15)]
        S['plan'] += [(30.0, 'do', lambda: setst(A['D14'], 2, True)), (33.0, 'shot', 'gas_00', g, 5000, 400), (34.0, 'do', lambda: setst(A['D14'], 3, False))]
        S['plan'] += [(34.0 + t, 'shot', 'gas_%02d' % t, g, 5000, 400) for t in (2, 5, 8, 11, 14, 16, 17, 18, 19, 20, 21, 22, 23, 24, 26, 34)]
        S['plan'].append((34.0 + 15, 'shot', 'gas_near', g, 2300, 1700))
        S['plan'].sort(key=lambda q: q[0])
        S['plan'] += [(70.0, 'shot', 'lie_lit', l_, 11000, 0), (71.0, 'do', lambda: setst(A['LIE'], 2, False))]
        S['plan'] += [(71.0 + t, 'shot', 'lie_fall_%02d' % t, l_, 11000, 0) for t in (1, 3, 5, 7, 12)]
        S['step'], S['t0'] = 1, GS.get_time_seconds(w)
        return
    t = GS.get_time_seconds(w) - S['t0']
    ahead = next((q for q in S['plan'] if q[1] == 'shot'), None)
    if ahead:
        _, _, name, (x, y), arm, up = ahead
        o = V(x, y, (S['a']['VEL_Lie_%s' % ('3' if 'crater' in name else name[name.index('_dark') - 1] if '_dark' in name else '1')].get_actor_location().z if REAL else ground(w, x - 4000, y - 4500)) + up)
        deg = 57 if 'real_zoom' in name else 55
        p = math.radians(deg)
        S['cam'].set_actor_location(o + V(-arm * math.cos(p), 0, arm * math.sin(p)), False, True)
        S['cam'].set_actor_rotation(unreal.Rotator(roll=0, pitch=-deg, yaw=0), True)
        GS.get_player_controller(w, 0).set_view_target_with_blend(S['cam'], 0.0)
    if S['plan'] and t >= S['plan'][0][0]:
        q = S['plan'].pop(0)
        if q[1] == 'do':
            q[2]()
        else:
            unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + 'ue/' + (q[2][1:] if q[2][0] == '!' else 'play_' + q[2]) + '.png', camera=S['cam'])
            log('shot %s at %.2f' % (q[2], t))
    if not S['plan']:
        S['plan'] = None
        S['phase'], S['mark'] = 'last', S['t']


def step():
    w, p, d = ues.get_game_world(), S['phase'], S['t'] - S['mark']
    if p == 'load' and S['t'] > 15:
        place()
        if not FILM:                                                                 # boxes that exist when play starts are taken from the baked mesh, as in the real map
            unreal.SystemLibrary.execute_console_command(ues.get_editor_world(), 'RebuildNavigation')
        S['phase'], S['mark'] = 'nav', S['t']
    elif p == 'nav' and d > (5 if FILM else 45):
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
        S['phase'], S['mark'] = 'wait', S['t']
    elif p == 'wait' and w is not None and d > 25:
        GS.set_game_paused(w, False)
        for a in GS.get_all_actors_of_class(w, unreal.Actor):
            for t in a.get_editor_property('tags'):
                if str(t).startswith('T_'):
                    S['a'][str(t)[2:]] = a
        S['cam'] = S['a'].pop('CAM', None)
        S['phase'], S['mark'] = 'run', S['t']
    elif p == 'wait' and d > 300:
        raise RuntimeError('play never started')
    elif p == 'run':
        (film if FILM else logic)(w, d)
    elif p == 'last' and d > 6:
        log('finished')
        end()


def tick(delta):
    S['t'] += delta
    if S['busy'] or S['phase'] == 'done':
        return
    S['busy'] = True
    try:
        step()
    except Exception:  # noqa: BLE001
        log('ERROR ' + traceback.format_exc()[-900:])
        end()
    finally:
        S['busy'] = False


unreal.register_slate_post_tick_callback(tick)

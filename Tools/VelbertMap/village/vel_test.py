"""Shell holes, falling, crushing, navigation and cover of the Velbert village, in a throwaway editor on RTS_ToCopySmall (never saved). Run with vel_test.sh.

  1. every house: shells of four calibres through the hole system (debug hit): holes cut, slot material swapped to _WallHoles
  3. real fire: two Pz IV G shoot at two houses
  2. crushing: light, medium and heavy tanks drive through fifteen kinds of props; each must die by the vehicle and go
  4. every house killed: how deep, how long, actor gone (dust needs a graphics card: only its points are counted), the right remnant there, vehicles kept off the plot, infantry
     let through, cover points published at the remnant's sockets
Result: V:/RR_Velbert/village/test/result.json
"""
import json
import math
import os
import sys
import traceback

import unreal

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain')
import warsaw_common  # noqa: E402

warsaw_common.without_graphics()
OUT = 'V:/RR_Velbert/village/test/'
os.makedirs(OUT, exist_ok=True)
BP = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Village/Blueprints/BP_VEL_%s.BP_VEL_%s_C'
V = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/'
LIGHT = V + 'Ger_Light/PanzerII_Luchs/Ger_Vehicle_PanzerII_Luchs.Ger_Vehicle_PanzerII_Luchs_C'
MEDIUM = V + 'Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C'
HEAVY = V + 'Ger_Heavy/Tiger/Ger_Vehicle_TigerH1.Ger_Vehicle_TigerH1_C'
FILTERS = '/Game/RTS_Survival/Navigation/'
INFO = json.load(open('V:/RR_Velbert/blender/village/FBX/pieces.json'))
KEYS = [k for k, s in INFO.items() if s['kind'] in ('shell', 'ruin') and s.get('remnant')]
HOUSES = {k: (-10800 + 3400 * (i // 2), 2700 if i % 2 else -2700) for i, k in enumerate(KEYS)}
CRUSH = {'FenceRail_A': 1, 'FencePicket_B': 1, 'FenceWattle_A': 1, 'FieldGate': 1, 'Handcart_A': 1, 'Privy_A': 1, 'HayRack_A': 1, 'Signpost_Cross': 1, 'BusStop': 2, 'Apple_A': 2, 'WaysideCross': 2, 'StoneWall_A': 2, 'DryWall_A': 2, 'CartShed': 2, 'Well_A': 3}
if os.environ.get('NEW'):                                                          # the pieces of the small places instead
    CRUSH = {'LineRepair': 1, 'StoveCart': 1, 'HayWaggon': 1, 'ShepherdHut': 1, 'SawPlace': 1, 'LorryLoad': 1, 'HayBarn': 2, 'Trough': 2, 'LogPile': 3, 'BurntLorry': 3, 'Shrine': 3,
             'CampTent_A': 1, 'CampTent_B': 1, 'CampTent_C': 1, 'CampTent_D': 1, 'CampFuel': 1, 'CampStores': 1, 'CampWash': 1, 'CampDugout': 2}
LANE = {k: -11900 + (1250 if os.environ.get('NEW') else 1500) * i for i, k in enumerate(CRUSH)}
S = dict(phase='load', t=0.0, mark=0.0, log=[], res=dict(holes={}, fire={}, crush={}, fall={}), busy=False, a={}, tanks={}, shooter=None)
subs = unreal.get_editor_subsystem


def log(m):
    S['log'].append('%.1f %s' % (S['t'], m))
    unreal.log('VEL_VIL_TEST ' + m)


def finish():
    S['phase'] = 'done'
    r = S['res']
    bad = [k for k, v in r['holes'].items() if not v['ok']] + ['crush ' + k for k, v in r['crush'].items() if not v['ok']] + ['fall ' + k for k, v in r['fall'].items() if not v['ok']] + ['fire ' + k for k, v in r['fire'].items() if not v.get('holes')]
    json.dump(dict(failed=bad, result=r, log=S['log']), open(OUT + ('result_places.json' if os.environ.get('NEW') else 'result_crush.json' if os.environ.get('NO_FALL') else 'result.json'), 'w'), indent=1, default=str)
    log('RESULT holes %d, crush %d, fall %d of %d; shot down before: %s; failed: %s' % (len(r['holes']), len(r['crush']), len(r['fall']), len(KEYS), [k for k in KEYS if k not in r['fall']], bad))
    unreal.SystemLibrary.quit_editor()


def edw():
    return subs(unreal.UnrealEditorSubsystem).get_editor_world()


def gw():
    return subs(unreal.UnrealEditorSubsystem).get_game_world()


def alive(a):
    try:
        return a is not None and unreal.SystemLibrary.is_valid(a)
    except Exception:  # noqa: BLE001
        return False


def ground(w, x, y):
    h = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return h.to_tuple()[4].z if h and h.to_tuple()[0] else 0.0


def spawn(path, x, y, yaw, up=0, tag=None):
    c = unreal.load_class(None, path)
    if c is None:
        raise RuntimeError('no class ' + path)
    a = subs(unreal.EditorActorSubsystem).spawn_actor_from_class(c, unreal.Vector(x, y, ground(edw(), x, y) + up), unreal.Rotator(0, 0, yaw))
    if a is None:
        raise RuntimeError('not spawned: ' + path)
    if tag:
        a.set_editor_property('tags', [tag])
    return a


def comp(a, cls, name):
    return next(c for c in a.get_components_by_class(cls) if c.get_name() == name)


def mesh_of(a):
    names = {c.get_name(): c for c in a.get_components_by_class(unreal.StaticMeshComponent)}
    return names.get('StaticMesh') or names['MainMesh']


def place():
    for k, (x, y) in HOUSES.items():
        spawn(BP % (k, k), x, y, 90 if y < 0 else -90, tag='T_' + k)
    for k, kind in CRUSH.items():
        x = LANE[k]
        spawn(BP % (k, k), x, 0, 90 if INFO[k].get('cover') or k.startswith('F') else 0, tag='T_' + k)
        t = spawn((LIGHT, MEDIUM, HEAVY)[kind - 1], x, 1350, -90, 50, 'V_' + k)
        r = t.get_component_by_class(unreal.RTSComponent)
        if r:
            r.set_editor_property('owning_player', 1)


def tagged(tag):
    f = unreal.GameplayStatics.get_all_actors_with_tag(gw(), tag)
    return f[0] if f else None


def go(p):
    S['phase'], S['mark'] = p, S['t']


def since():
    return S['t'] - S['mark']


def hits(k):
    a = S['a'][k]
    m, h, t = mesh_of(a), a.get_component_by_class(unreal.WallHoleDamageComponent), a.get_actor_transform()
    area, missed, health = 0.0, 0, a.get_editor_property('Health')
    aims = a.get_editor_property('AimOffsetPoints')
    for i, p in enumerate(list(aims)[:5] if len(aims) > 1 else list(aims) * 3):
        goal = t.transform_location(p)
        yaw = math.radians(t.rotation.rotator().yaw + (0, 25, -20, 10, -30)[i % 5])
        start = goal + unreal.Vector(math.cos(yaw) * 2500, math.sin(yaw) * 2500, 150)
        d = (goal - start).normal()
        got = m.line_trace_component(start, start + d * 5000, False, False, False)
        if not got:
            missed += 1
            continue
        area += h.debug_fire_test_hit(got[0], d, float((50, 75, 88, 105, 75)[i % 5]))
    mats = [m.get_material(i).get_name() for i in range(m.get_num_materials())]
    S['res']['holes'][k] = dict(holes=h.get_hole_count(), m2=round(area, 2), missed=missed, aims=len(aims), materials=mats, health=health, ok=h.get_hole_count() > 0 and any('WallHoles' in q for q in mats))


def nav(agent):
    return next((n for n in unreal.GameplayStatics.get_all_actors_of_class(gw(), unreal.RecastNavMesh) if agent in n.get_name()), None)


def on_nav(p, agent):
    try:
        r = unreal.NavigationSystemV1.project_point_to_navigation(gw(), p, nav(agent), None, unreal.Vector(25, 25, 120))
        return bool(r[0]) if isinstance(r, tuple) else r is not None and r is not False
    except Exception as e:  # noqa: BLE001
        return repr(e)[:60]


def share(k, agent):
    """Share of the plot on the agent's navmesh (5 x 5 points)."""
    s, (x, y) = INFO[k], HOUSES[k]
    z = S['z'][k]
    n = [on_nav(unreal.Vector(x + s['w'] * 100 * (i / 5 - .4), y + s['d'] * 100 * (j / 5 - .4), z + 20), agent) for i in range(5) for j in range(5)]
    return round(sum(v is True for v in n) / 25, 2) if all(isinstance(v, bool) for v in n) else str(n[0])


def cover_points(a):
    sub = next((q for q in unreal.ObjectIterator(unreal.RTSCoverFinderWorldSubsystem) if q.get_outer() == gw()), None)
    if sub is None:
        return 'no cover subsystem'
    m = mesh_of(a)
    socks = [m.get_socket_transform(n, unreal.RelativeTransformSpace.RTS_WORLD).translation for n in m.get_all_socket_names() if 'prone' in str(n)]
    pts = [p.get_editor_property('location') for p in sub.find_cover_points_in_radius(a.get_actor_location(), 1400.0)]
    return dict(points_within_14m=len(pts), sockets=len(socks), points_at_sockets=sum(any(math.hypot(p.x - s.x, p.y - s.y) <= 40 for p in pts) for s in socks))


def fell(k, a):
    f, s = S['fall'][k], INFO[k]
    x, y = HOUSES[k]
    want = 'BP_VEL_' + s['remnant'] + '_C'
    r = [q for q in unreal.GameplayStatics.get_all_actors_of_class(gw(), unreal.Actor) if q.get_class().get_name().startswith('BP_VEL_Remnant') and math.hypot(q.get_actor_location().x - x, q.get_actor_location().y - y) < 300]
    names = [q.get_class().get_name() for q in r]
    out = dict(gone=not alive(a), gone_at=f['gone'], sink_time=f['time'], deepest=round(f['low']), height=round(s['bounds'][5]), dust_points=f['points'], remnant=names, remnant_at=f['seen'], cover=cover_points(r[0]) if r else None,
               heavy=share(k, 'HeavyTank'), light=share(k, 'LightTank'), infantry=share(k, 'Character'), dz=round(r[0].get_actor_location().z - S['z'][k], 1) if r else None)
    out['ok'] = out['gone'] and names in ([want], ['BP_VEL_Remnant_%s_C' % s['remnant']]) and -f['low'] >= s['bounds'][5] and f['points'] > 4 and isinstance(out['heavy'], float) and out['heavy'] < .1 < out['infantry']
    S['res']['fall'][k] = out
    log('%s %s' % (k, json.dumps(out)))


def tick(delta):
    S['t'] += delta
    if S['busy'] or S['phase'] == 'done':
        return
    S['busy'] = True
    try:
        step()
        if S['t'] > 900 and S['phase'] != 'done':
            log('timeout in ' + S['phase'])
            finish()
    except Exception as e:  # noqa: BLE001
        log('ERROR %r %s' % (e, traceback.format_exc()[-700:]))
        finish()
    finally:
        S['busy'] = False


def step():
    p = S['phase']
    if p == 'load' and S['t'] > 15:
        place()
        unreal.SystemLibrary.execute_console_command(edw(), 'RebuildNavigation')
        go('nav')
    elif p == 'nav' and since() > 10:
        subs(unreal.LevelEditorSubsystem).editor_request_begin_play()
        go('wait')
    elif p == 'wait':
        if gw() is not None:
            unreal.GameplayStatics.set_game_paused(gw(), False)
            go('play')
        elif since() > 150:
            log('play never started')
            finish()
    elif p == 'play' and since() > 14:
        S['a'] = {k: tagged('T_' + k) for k in KEYS + list(CRUSH)}
        S['tanks'] = {k: tagged('V_' + k) for k in CRUSH}
        missing = [k for k, v in list(S['a'].items()) + list(S['tanks'].items()) if v is None]
        S['z'] = {k: a.get_actor_location().z for k, a in S['a'].items()}
        log('in play; missing %s; on the plots before: heavy %s, infantry %s' % (missing, {k: share(k, 'HeavyTank') for k in KEYS[:4]}, {k: share(k, 'Character') for k in KEYS[:4]}))
        for k in KEYS + (list(CRUSH) if os.environ.get('NEW') else []):
            hits(k)
        log('holes %s' % json.dumps(S['res']['holes']))
        S['cr'] = {}
        for k, t in S['tanks'].items():
            q = unreal.Vector(LANE[k], -1350, ground(gw(), LANE[k], -1350) + 20)
            S['cr'][k] = dict(order=str(t.move_to_location(q, True, unreal.Rotator(0, 0, -90), False))[-20:] if alive(t) else 'tank dead', first=None, gone=None, low=0.0)
        go('drive')
    elif p == 'drive':
        for k, c in S['cr'].items():
            a, t = S['a'][k], S['tanks'][k]
            if alive(t):
                c['tank'] = [round(t.get_actor_location().x - LANE[k]), round(t.get_actor_location().y)]
            if alive(a):
                z, rot = a.get_actor_location().z - S['z'][k], mesh_of(a).get_world_rotation()
                c['low'] = min(c['low'], round(z))
                if c['first'] is None and (z < -1 or abs(rot.roll) + abs(rot.pitch) > 1):
                    c['first'] = dict(s=round(since(), 1), tank=c.get('tank'))
            elif c['gone'] is None:
                c['gone'] = round(since(), 1)
        if since() > 32:
            for k, c in S['cr'].items():
                c['ok'] = ((c['gone'] is not None and c['first'] is not None) or k == 'FieldGate') and c.get('tank', [0, 1e4])[1] < -300      # the gate stands open: a light tank fits between its posts
                S['res']['crush'][k] = c
            log('crush %s' % json.dumps(S['res']['crush']))
            if os.environ.get('NEW'):
                finish()
                return
            S['fire'] = {}
            for shooter, target in (('WaysideCross', 'Kotten_A'), ('DryWall_A', 'Barn_A')):                  # they stand right in front of these houses now
                S['fire'][target] = S['a'][target].get_component_by_class(unreal.WallHoleDamageComponent).get_hole_count()
                log('%s: attack order %s' % (target, S['tanks'][shooter].attack_actor(S['a'][target], True)))
            go('fire')
    elif p == 'fire' and since() > 28:
        for k, n0 in S['fire'].items():
            a = S['a'][k]
            S['res']['fire'][k] = dict(dead=not alive(a)) if not alive(a) else dict(health=a.get_editor_property('Health'), holes=a.get_component_by_class(unreal.WallHoleDamageComponent).get_hole_count() - n0)
        log('fire %s' % S['res']['fire'])
        for q in S['tanks'].values():
            if alive(q):
                q.stop_command()
        S['queue'], S['fall'] = [] if os.environ.get('NO_FALL') else [k for k in KEYS if alive(S['a'][k])], {}
        go('kill')
    elif p == 'kill':
        S['now'] = [k for k in (S['queue'].pop(0) for _ in range(min(2, len(S['queue'])))) if alive(S['a'][k])]
        if not S['now']:
            if not S['queue']:
                finish()
            return
        for k in S['now']:
            a = S['a'][k]
            S['fall'][k] = dict(time=a.get_editor_property('SinkTime'), low=0.0, gone=None, points=len(a.get_editor_property('DeathHeapsSmall')), seen=None)
            unreal.GameplayStatics.apply_damage(a, 1e7, None, None, unreal.DamageType)
        go('falling')
    elif p == 'falling':
        for k in S['now']:
            f, a = S['fall'][k], S['a'][k]
            if alive(a):
                f['low'] = min(f['low'], mesh_of(a).get_world_location().z - S['z'][k])
            elif f['gone'] is None:
                f['gone'] = round(since(), 1)
            if f['seen'] is None and since() > .3 and any(q.get_class().get_name().startswith('BP_VEL_Remnant') and abs(q.get_actor_location().x - HOUSES[k][0]) < 300 and abs(q.get_actor_location().y - HOUSES[k][1]) < 300
                                                         for q in unreal.GameplayStatics.get_all_actors_of_class(gw(), unreal.DestructableEnvActor)):
                f['seen'] = round(since(), 2)
        if since() > 12:
            for k in S['now']:
                fell(k, S['a'][k])
            go('kill')


unreal.register_slate_post_tick_callback(tick)
log('loaded, %d houses, %d props' % (len(KEYS), len(CRUSH)))

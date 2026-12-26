"""Test of the Paris street set in a throwaway editor on RTS_ToCopySmall (map never saved). Launch: test.sh logic|pics furniture|station
logic (-nullrhi): 1 every prop is driven at by the smallest vehicle that must crush it, five also by one that must not;
  2 cover sockets of the wrecks and barricades are published and used by a squad under threat;
  3 the station: infantry path to the inside closed / opened / closed again, vehicles kept out, a squad really walks in.
pics (graphics card): avenue and station from the game camera.  Results: Saved/Paris/streets/test_<part>.json, pic_*.png"""
import json
import math
import os
import sys
import traceback

import unreal as u

sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/streets/', 'D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/']
import gh_battle_test as B  # noqa: E402  (unit classes and small world helpers)
import streets_table as tab  # noqa: E402

MODE = os.environ.get('STREETS_MODE', 'logic')
PART = os.environ.get('STREETS_PART', 'furniture')      # station needs the C++ class AParisMetroStation in the running editor's DLL
RESULT = tab.SAVED + 'test_%s.json' % PART
NEED = {tab.ANY: 'light', tab.MEDIUM: 'medium', tab.HEAVY: 'heavy'}
LANES = [(n, NEED[r['rule']], True) for n, r in list(tab.PROPS.items()) + list(tab.COVER.items()) if n != 'AdPanelWall_A']   # hangs on a wall, no vehicle gets there
LANES += [('Fountain', 'light', False), ('CarSaloon', 'light', False), ('BusFallen', 'medium', False), ('MetroEntrance', 'light', False), ('PavingBarricade', 'light', False)]
if PART == 'cover':
    LANES = [x for x in LANES if x[0] == 'AwningFrame']
PER_BATCH, STEP, X0 = 18, 1300.0, -11500.0
FILTER = '/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_%s.RTS_NavFilter_%s_C'
STATION = (-3000.0, 0.0)
S = dict(t=0.0, mark=0.0, phase='load', batch=0, out=dict(lanes=[]), busy=False)


def log(x):
    u.log_warning('STREETS_TEST ' + str(x))


def go(phase):
    S['phase'], S['mark'] = phase, S['t']


def since():
    return S['t'] - S['mark']


def ground(w, x, y):
    h = u.SystemLibrary.line_trace_single(w, u.Vector(x, y, 20000), u.Vector(x, y, -20000), u.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], u.DrawDebugTrace.NONE, True)
    return h.to_tuple()[4].z if h and h.to_tuple()[0] else 0.0


def bp(name):
    c = u.load_class(None, f'{tab.ROOT}/BP_Paris{"_" if name != "MetroStation" else ""}{name}.BP_Paris{"_" if name != "MetroStation" else ""}{name}_C')
    if c is None:
        raise RuntimeError('no Blueprint for ' + name)
    return c


def put(w, cls, x, y, yaw=0.0, up=0.0):
    return u.MissionMapTestLibrary.map_test_spawn_actor(w, cls, u.Vector(x, y, ground(w, x, y) + up), u.Rotator(0.0, 0.0, yaw))


def alive(a):
    try:
        return a is not None and u.SystemLibrary.is_valid(a)
    except Exception:  # noqa: BLE001
        return False


def cleanup(w):
    B.clear_units(w)
    for a in u.GameplayStatics.get_all_actors_of_class(w, u.Actor):
        try:
            if a.get_class().get_name().startswith('BP_Paris'):
                a.destroy_actor()
        except Exception:  # noqa: BLE001
            pass


def path(w, a, b, agent='Characters', nav=None):
    """('ok' | 'partial' | 'none', length)"""
    p = u.NavigationSystemV1.find_path_to_location_synchronously(w, a, b, nav, u.load_class(None, FILTER % (agent, agent)))
    pts = list(p.get_editor_property('path_points')) if p else []
    if len(pts) < 2:
        return 'none', 0
    end = math.hypot(pts[-1].x - b.x, pts[-1].y - b.y)
    return ('partial' if p.is_partial() or end > 90 else 'ok'), round(sum((pts[i + 1] - pts[i]).length() for i in range(len(pts) - 1)))


def cover_sub(w):
    for s in u.ObjectIterator(u.RTSCoverFinderWorldSubsystem):
        if s.get_outer() == w or s.get_world() == w:
            return s


def soldiers(w):
    return [a for a in u.GameplayStatics.get_all_actors_of_class(w, u.SquadUnit) if alive(a) and a.get_class().get_name().startswith('Ger_Inf')]


# ------------------------------------------------------------------ phases
OFFSET = {'AwningFrame': 160.0}      # drive through its front posts: the cloth is above a tank


def lanes_start(w):
    cleanup(w)
    S['rows'] = []
    for k, (prop, tank, must) in enumerate(LANES[S['batch'] * PER_BATCH:(S['batch'] + 1) * PER_BATCH]):
        x = X0 + k * STEP
        a = put(w, bp(prop), x - OFFSET.get(prop, 0.0), 0.0, 0.0)
        t = put(w, u.load_class(None, B.FACTION['ger'][tank]), x, -1900.0, 90.0, 110.0)
        S['rows'].append(dict(prop=prop, tank=tank, must=must, a=a, t=t, x=x, at=None, near=1e9))
    go('lanes_order')


def lanes_order(w):
    if since() < 6:
        return
    for r in S['rows']:
        B.set_owner(r['t'], 1)
        y1 = 2000.0
        r['order'] = str(r['t'].move_to_location(u.Vector(r['x'], y1, ground(w, r['x'], y1)), True, u.Rotator(0, 0, 90.0), False))
    go('lanes_drive')


def lanes_drive(w):
    for r in S['rows']:
        if not alive(r['a']):
            r['at'] = r['at'] or round(since(), 1)
        elif alive(r['t']):
            p, q = r['t'].get_actor_location(), r['a'].get_actor_location()
            r['near'] = min(r['near'], math.hypot(p.x - q.x, p.y - q.y))
    if since() < 34:
        return
    left = sorted(a.get_class().get_name() for a in u.GameplayStatics.get_all_actors_of_class(w, u.Actor) if 'Paris_Remnant' in a.get_class().get_name())
    for r in S['rows']:
        crushed = r['at'] is not None
        end = r['t'].get_actor_location() if alive(r['t']) else None
        row = dict(prop=r['prop'], tank=r['tank'], crushed=crushed, at_s=r['at'], expected=r['must'], nearest_cm=round(r['near']),
                   tank_end_y=round(end.y) if end else None, ok=crushed == r['must'])
        S['out']['lanes'].append(row)
        log(row)
    S['out'].setdefault('remnants', []).append(left)
    S['batch'] += 1
    go('lanes') if S['batch'] * PER_BATCH < len(LANES) else finish()


def place_before_play():
    """The cover system reads mesh sockets at map start only, so these pieces go into the (never saved) map first."""
    w = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    if PART == 'cover':
        for k, name in enumerate(tab.COVER):
            x = -10000.0 + k * 3600.0
            put(w, bp(name), x, 0.0, 90.0 if 'Barricade' in name else 0.0)
    elif PART == 'station':
        put(w, bp('MetroStation'), *STATION, 0.0)
    u.SystemLibrary.execute_console_command(w, 'RebuildNavigation')


def placed(w, name):
    found = [a for a in u.GameplayStatics.get_all_actors_of_class(w, u.Actor) if a.get_class().get_name() == bp(name).get_name()]
    if len(found) != 1:
        raise RuntimeError('%s placed %d times' % (name, len(found)))
    return found[0]


def cover_start(w):
    S['cover'] = {}
    for k, name in enumerate(tab.COVER):
        x = -10000.0 + k * 3600.0
        a = placed(w, name)
        sq = put(w, u.load_class(None, B.FACTION['ger']['infantry']), x, -1300.0, 90.0, 100.0)
        en = put(w, u.load_class(None, B.FACTION['rus']['infantry']), x, 3300.0, -90.0, 100.0)
        S['cover'][name] = dict(a=a, sq=sq, en=en, x=x)
    go('cover_order')


def cover_order(w):
    if since() < 12:
        return
    out = S['out']['cover'] = {}
    for name, r in S['cover'].items():
        B.set_owner(r['sq'], 1)
        B.set_owner(r['en'], 2)
        mesh = [c for c in r['a'].get_components_by_class(u.StaticMeshComponent) if c.get_name() == 'MainMesh'][0]
        r['spots'] = [(str(s), mesh.get_socket_location(s)) for s in mesh.get_all_socket_names()]
        pts = [p.get_editor_property('location') for p in cover_sub(w).find_cover_points_in_radius(r['a'].get_actor_location(), 900.0)]
        hit = [n for n, q in r['spots'] if any(math.hypot(p.x - q.x, p.y - q.y) < 45 for p in pts)]
        out[name] = dict(sockets=len(r['spots']), published=len(hit), missing=[n for n, _ in r['spots'] if n not in hit])
        r['order'] = str(r['sq'].move_to_location(u.Vector(r['x'], -330.0, ground(w, r['x'], -330.0)), True, u.Rotator(0, 0, 90.0), False))
    for a in u.GameplayStatics.get_all_actors_of_class(w, u.SquadUnit):
        hc = a.get_component_by_class(u.HealthComponent)
        if hc:
            hc.set_max_health(50000.0)
            hc.set_current_health(50000.0)
    go('cover_wait')


def cover_wait(w):
    if since() < 32:
        return
    men = soldiers(w)
    for name, r in S['cover'].items():
        used = set()
        for m in men:
            p = m.get_actor_location()
            for n, q in r['spots']:
                reach = 60.0 if n.startswith('crouch') else 130.0
                if math.hypot(p.x - q.x, p.y - q.y) < reach:
                    used.add(n)
        near = [m for m in men if math.hypot(m.get_actor_location().x - r['x'], m.get_actor_location().y) < 1000]
        S['out']['cover'][name].update(used=sorted(used), soldiers=len(near))
        log((name, S['out']['cover'][name]))
    go('lanes')                          # then the awning alone


def station_start(w):
    x, y = STATION
    S['st'] = placed(w, 'MetroStation')
    S['sq'] = put(w, u.load_class(None, B.FACTION['ger']['infantry']), x + 1700.0, y + 60.0, 180.0, 100.0)
    go('station_closed')


def station_paths(w, key):
    st = S['st']
    inside, exit_ = st.get_rescue_inside_location(), st.get_rescue_exit_location()
    far = u.Vector(STATION[0] + 2000.0, STATION[1] + 60.0, exit_.z)
    up = u.Vector(0, 0, 20)
    navs = {round(n.get_editor_property('agent_radius')): n for n in u.GameplayStatics.get_all_actors_of_class(w, u.RecastNavMesh)}
    r = dict(is_opened=st.get_is_opened(), to_exit=path(w, far + up, exit_ + up), to_barricade=path(w, far + up, u.Vector(STATION[0] - 200.0, STATION[1] + 150.0, exit_.z) + up),
             to_inside=path(w, far + up, inside + up), inside_to_exit=path(w, inside + up, exit_ + up),
             light_tank_to_exit=path(w, far + up, exit_ + up, 'LightTanks', navs.get(120)), navs=sorted(navs),
             light_tank_to_mouth=path(w, far + up, u.Vector(STATION[0] + 200.0, STATION[1] + 150.0, exit_.z) + up, 'LightTanks', navs.get(120)),
             exit=[round(v) for v in (exit_.x - STATION[0], exit_.y - STATION[1], exit_.z)])
    S['out'].setdefault('station', {})[key] = r
    log((key, r))


def tick_station(w):
    p = S['phase']
    st = S['st']
    if p in ('station_walk', 'station_out') and S['t'] - S.get('sampled', 0) > 4:
        S['sampled'] = S['t']
        S['out'].setdefault('walk', []).append((p, round(since()), sorted((round(m.get_actor_location().x - STATION[0]), round(m.get_actor_location().y - STATION[1])) for m in soldiers(w))))
    if p == 'station_closed' and since() > 9:
        station_paths(w, 'closed')
        st.set_opened(True)
        st.set_opened(True)
        go('station_opened')
    elif p == 'station_opened' and since() > 8:
        bar = [c for c in st.get_components_by_class(u.StaticMeshComponent) if c.get_name() == 'BarricadeMesh'][0]
        lamp = [c for c in st.get_components_by_class(u.StaticMeshComponent) if c.get_name() == 'SignalLampMesh'][0]
        S['out']['station_look'] = dict(barricade_yaw=round(bar.get_relative_transform().rotation.rotator().yaw, 1), lamp=lamp.get_material(0).get_name(), ticking=st.is_actor_tick_enabled())
        log(S['out']['station_look'])
        station_paths(w, 'opened')
        B.set_owner(S['sq'], 1)
        q = st.get_rescue_inside_location()
        S['out']['squad_in_order'] = str(S['sq'].move_to_location(q, True, u.Rotator(0, 0, 180.0), False))
        go('station_walk')
    elif p == 'station_walk' and since() > 26:
        q = st.get_rescue_inside_location()
        S['out']['squad_inside'] = sorted((round(m.get_actor_location().x - q.x), round(m.get_actor_location().y - q.y)) for m in soldiers(w))
        q = st.get_rescue_exit_location()
        S['sq'].move_to_location(q, True, u.Rotator(0, 0, 0.0), False)
        go('station_out')
    elif p == 'station_out' and since() > 24:
        q = st.get_rescue_exit_location()
        S['out']['squad_at_exit'] = sorted((round(m.get_actor_location().x - q.x), round(m.get_actor_location().y - q.y)) for m in soldiers(w))
        st.set_opened(False)
        go('station_reclosed')
    elif p == 'station_reclosed' and since() > 8:
        station_paths(w, 'closed_again')
        finish()


# ------------------------------------------------------------------ pictures
def avenue(w):
    """One side of an avenue along Y, the road at x > 0."""
    Q = [('TreeDead', -500, y, y) for y in (-2400, -1600, 800, 1600, 2400)] + [('TreeStump', -500, 0, 40)]
    Q += [('LampSingle', -430, -2000, 0), ('LampCluster', -430, -800, 0), ('LampSingle_Bent', -430, 400, 180), ('LampCluster_Fallen', -430, 1200, 200), ('LampSingle', -430, 2000, 0)]
    Q += [('Kiosk', -700, -1250, 0), ('AdColumn', -560, -420, 0), ('MetroEntrance', -900, 420, 90), ('Bench', -620, -40, 0), ('Fountain', -640, 1000, 0), ('TramStop', -480, 1650, 0),
          ('AwningFrame', -1300, -650, 0), ('CafeSet', -1130, -720, 5), ('CafeSet_Tumbled', -1110, -380, 0), ('AdPanelWall_A', -1300, 120, 0), ('AdPanelWall_B', -1300, -180, 0),
          ('BollardChain', -400, -1250, 0), ('BollardChain_Broken', -400, 150, 0), ('CarSaloon', 40, -500, 82), ('CarSmall', 130, 330, 110), ('CarVan', 80, 1250, 95), ('BusFallen', 850, -850, 60),
          ('PavingBarricade', 620, 520, 90), ('PavingBarricade_Short', 1050, 700, 75), ('AdHoarding', -1150, 1500, 0), ('Kiosk_Burnt', -800, -2000, 0), ('AdColumn_Fallen', -640, 2150, 80), ('Bench_Broken', -640, 1330, 0),
          ('MetroEntrance_Broken', 2200, 300, 90)]
    for n, x, y, yaw in Q:
        put(w, bp(n), x, 7000.0 + y, float(yaw))


SHOTS = [  # name, target (x, y, z above ground), distance, pitch, yaw the camera looks along
    ('warm', (0, 7000, 0), 3000, 50, 180), ('avenue_30m', (-150, 7000, 0), 3000, 50, 180), ('avenue_18m', (-500, 6600, 0), 1700, 46, 172), ('avenue_18m_b', (-450, 7900, 0), 1700, 46, 186),
    ('road_20m', (500, 6700, 0), 2000, 50, 160), ('wrecks_back', (700, 7100, 0), 1700, 45, 0),
    ('station_south', (-2950, 0, 60), 2000, 52, 0), ('station_north', (-2950, 0, 80), 1700, 45, 180), ('station_mouth', (-3200, 80, 90), 1000, 38, 165), ('OPEN', None, 0, 0, 0),
    ('station_opened', (-3200, 80, 90), 1000, 38, 165), ('station_opened_south', (-2950, 0, 60), 1700, 58, 20),
    ('FULL', None, 0, 0, 0), ('station_full_mouth', (-3200, 80, 90), 1000, 38, 165), ('station_full_north', (-2950, 0, 80), 1700, 45, 180), ('station_full_south', (-2950, 0, 60), 2000, 52, 0),
    ('avenue_full_30m', (-150, 7000, 0), 3000, 50, 180), ('avenue_full_18m', (-500, 6600, 0), 1700, 46, 172), ('avenue_full_18m_b', (-450, 7900, 0), 1700, 46, 186), ('avenue_full_road', (500, 6700, 0), 2000, 50, 160)]


def pics(w):
    if S['phase'] == 'pics_place':
        if PART == 'furniture':
            cleanup(w)
            avenue(w)
        else:
            S['st'] = placed(w, 'MetroStation')
        S['sq'] = put(w, u.load_class(None, B.FACTION['ger']['infantry']), STATION[0] + 500.0, STATION[1] + 130.0, 180.0, 60.0)
        put(w, u.load_class(None, B.FACTION['ger']['medium']), 700.0, 7000.0, 90.0, 60.0)
        S['cam'] = u.MissionMapTestLibrary.map_test_spawn_actor(w, u.CameraActor, u.Vector(0, 0, 3000), u.Rotator())
        S['cam'].root_component.set_mobility(u.ComponentMobility.MOVABLE)
        S['cam'].get_component_by_class(u.CameraComponent).set_editor_property('field_of_view', 90.0)
        S['shots'] = [x for x in SHOTS if x[0] in ('warm', 'FULL') or (x[0].startswith('station') or x[0] == 'OPEN') == (PART == 'station')]
        go('pics_wait')
    elif S['phase'] == 'pics_wait' and since() > 45:
        go('pics_aim')
    elif S['phase'] == 'pics_aim' and since() > 2.5:
        if not S['shots']:
            u.SystemLibrary.execute_console_command(w, 'ListTextures')      # sizes in memory, for blurred pictures
            finish()
            return
        name, t, d, pitch, yaw = S['shots'][0]
        if name == 'OPEN':
            S['shots'].pop(0)
            S['st'].set_opened(True)
            go('pics_opening')
            return
        if name == 'FULL':              # whole textures in memory: tells a streaming delay from a bad texture
            S['shots'].pop(0)
            u.SystemLibrary.execute_console_command(w, 'ListTextures')
            for k in ('BC', 'N', 'ORM'):
                u.load_asset(f'{tab.ROOT}/Textures/T_ParisStreets_{k}').set_force_mip_levels_to_be_resident(600.0, 0)
            go('pics_opening')
            return
        a, b = math.radians(yaw), math.radians(pitch)
        z = ground(w, t[0], t[1]) + t[2]
        S['cam'].set_actor_location_and_rotation(u.Vector(t[0] - math.cos(a) * math.cos(b) * d, t[1] - math.sin(a) * math.cos(b) * d, z + math.sin(b) * d),
                                                 u.Rotator(roll=0.0, pitch=-pitch, yaw=yaw), False, True)
        u.GameplayStatics.get_player_controller(w, 0).set_view_target_with_blend(S['cam'], 0.0)
        u.SystemLibrary.execute_console_command(w, 'ShowFlag.PostProcessMaterial 0')     # fog of war
        go('pics_shoot')
    elif S['phase'] == 'pics_opening' and since() > 5:
        go('pics_aim')
    elif S['phase'] == 'pics_shoot' and since() > 4:
        name = S['shots'].pop(0)[0]
        S['busy'] = True
        u.AutomationLibrary.take_high_res_screenshot(1600, 900, f'{tab.SAVED}pic_{name}.png', camera=S['cam'])
        S['busy'] = False
        go('pics_aim')


def finish():
    if MODE == 'logic':
        json.dump(S['out'], open(RESULT, 'w'), indent=1, default=str)
        bad = [r['prop'] + '/' + r['tank'] for r in S['out']['lanes'] if not r['ok']]
        log('RESULT lanes %d, wrong: %s' % (len(S['out']['lanes']), bad))
    log('RESULT done')
    S['phase'] = 'done'
    u.get_editor_subsystem(u.LevelEditorSubsystem).editor_request_end_play()
    u.SystemLibrary.quit_editor()


def tick(delta):
    S['t'] += delta
    if S['busy'] or S['phase'] == 'done':
        return
    try:
        if S['phase'] == 'load':
            if S['t'] > 15 and not S.get('placed'):
                S['placed'] = S['t']
                place_before_play()
            elif S.get('placed') and S['t'] - S['placed'] > 15:
                u.get_editor_subsystem(u.LevelEditorSubsystem).editor_request_begin_play()
                go('pie')
            return
        w = B.world()
        if S['phase'] == 'pie':
            if w is None or since() < 14:
                return
            u.GameplayStatics.set_game_paused(w, False)
            go(dict(furniture='lanes', cover='cover', station='station')[PART] if MODE == 'logic' else 'pics_place')
            return
        if S['phase'].startswith('station_'):
            tick_station(w)
        elif S['phase'].startswith('pics'):
            pics(w)
        else:
            dict(lanes=lanes_start, lanes_order=lanes_order, lanes_drive=lanes_drive, cover=cover_start, cover_order=cover_order, cover_wait=cover_wait, station=station_start)[S['phase']](w)
    except Exception:  # noqa: BLE001
        log('ERROR ' + traceback.format_exc().replace('\n', ' | '))
        finish()


u.register_slate_post_tick_callback(tick)
log('started ' + MODE)

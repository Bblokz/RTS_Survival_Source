"""Two questions about falling houses, in a throwaway editor on RTS_ToCopySmall (never saved). Env FALL_MODE:
  squads  (no graphics needed) a rifle squad at a house that falls: soldiers in cover at the front (45 cm from the wall), inside the nav box of
          the front wall, and in the middle of the house. 2 s after the house is gone they are ordered 25 m away; 25 s later all must be there.
          The same on a Berlin ruin.
  cost    (graphics card) five houses fall within 2 s in one view: frame time before, worst, after; five Berlin ruins; then five Warsaw houses
          with all, 1/2, 1/3 and 1/4 of the dust points. The variant that costs no more than Berlin is written to cost.json.
          Then the pictures: Ger_Warschau is loaded (never saved), filled by place.py, and three of its houses fall with that variant: a small
          one, a tall one, a roofless one; pictures before, at 1.0, 2.4, 5 s and 10 s after they are under. Play mode does not start there in
          200 s: the same pictures on the test map (war_headless_test.py look).
  map     only that second half (without graphics: a rehearsal, no pictures).
"""
import json
import math
import os
import sys

import unreal

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/tenements')
import war_death as WD  # noqa: E402

MODE = os.environ.get('FALL_MODE', 'squads')
OUT = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/tenements/test/'
WAR = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Tenements/Blueprints/BP_WAR_House_%s'
BER = '/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_%s'
SQUAD = '/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C'
S = dict(phase='load', t=0.0, mark=0.0, log=[], result={}, squads={}, frames=[], busy=False)
PICTURES = OUT + 'fall/'
os.makedirs(PICTURES, exist_ok=True)
MAP_HOUSES = [(('O65A', 'O50A', 'O45A'), (-1500, -14700)), (('T16A', 'T12A', 'TC12A', 'P16A'), (-24500, -17700)), (('T12C', 'T16C', 'T12B', 'T10B', 'T16D', 'T16B', 'T12F'), (-24500, -17700))]     # small, tall, roofless: first kind that stands on the map, nearest to
TIMES = [1.0, 2.4, 5.0]
NO_GPU = 'nullrhi' in unreal.SystemLibrary.get_command_line().lower()
if NO_GPU:                                                                   # the editor's own spawn crashes without a viewport
    sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain')
    import warsaw_common
    warsaw_common.without_graphics()
SQUAD_HOUSES = {'T16A': (-9000, WAR), 'T12C': (-5000, WAR), 'O65A': (-1000, WAR), 'TS5': (3000, WAR), 'E5_Shell1St_A': (7000, BER)}
BERLIN5 = ['B7_WallCore', 'E3_CoreRow', 'E2_Courtyard', 'E7_HalfHouse_A', 'E5_Shell1St_A']
WARSAW5 = ['T16A', 'T12C', 'O65A', 'P16A', 'T10B']
SETS = [('berlin', None), ('warsaw_1', 1), ('warsaw_2', 2), ('warsaw_3', 3), ('warsaw_4', 4)]


def log(m):
    S['log'].append('%.1f %s' % (S['t'], m))
    unreal.log('WAR_TEN_FALL ' + m)


def finish():
    S['phase'] = 'done'
    json.dump(dict(log=S['log'], result=S['result']), open(OUT + 'fall_%s.json' % MODE, 'w'), indent=1, default=str)
    unreal.SystemLibrary.quit_editor()


def editor_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def alive(a):
    try:
        return a is not None and unreal.SystemLibrary.is_valid(a)
    except Exception:  # noqa: BLE001
        return False


def ground(world, x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                 False, [], unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit and hit.to_tuple()[0] else 0.0


def cls(path):
    return unreal.load_class(None, '%s.%s_C' % (path, path.rsplit('/', 1)[1]))


def spawn(c, x, y, z, yaw):
    a = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(c, unreal.Vector(x, y, z), unreal.Rotator(0, 0, yaw))
    if a is None:
        raise RuntimeError('not spawned: %s' % c)
    return a


def go(phase):
    S['phase'], S['mark'] = phase, S['t']


def since():
    return S['t'] - S['mark']


def kill(actor):
    unreal.GameplayStatics.apply_damage(actor, 1.0e7, None, None, unreal.DamageType)


def dist2(a, b):
    return math.hypot(a.x - b.x, a.y - b.y)


# ------------------------------------------------------------------ squads
def place_squads():
    w = editor_world()
    for key, (x, folder) in SQUAD_HOUSES.items():
        spawn(cls(folder % key), x, 0, ground(w, x, 0), 90).set_actor_label('FALL_' + key)       # front (+X) looks to +Y
        q = spawn(unreal.load_class(None, SQUAD), x, 2200, ground(w, x, 2200) + 100, 90)
        q.get_component_by_class(unreal.RTSComponent).set_editor_property('owning_player', 1)


def soldiers(x):
    return [u for u in unreal.GameplayStatics.get_all_actors_of_class(game_world(), unreal.SquadUnit)
            if alive(u) and u.get_class().get_name().startswith('Ger_Inf') and abs(u.get_actor_location().x - x) < 1700 and abs(u.get_actor_location().y) < 4500]


def house_at(x, folder, key):
    name = (folder % key).rsplit('/', 1)[1] + '_C'
    near = [a for a in unreal.GameplayStatics.get_all_actors_of_class(game_world(), unreal.Actor) if a.get_class().get_name() == name]
    return near[0] if near else None


def seat(key):
    x, folder = SQUAD_HOUSES[key]
    house = house_at(x, folder, key)
    box = [c for c in house.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == 'StaticMesh'][0].static_mesh.get_bounding_box()
    depth = WD.houses()[key]['d'] * 50 if folder == WAR else box.max.x
    row, men = [], soldiers(x)
    for i, u in enumerate(men):
        how = ('cover', 'wall box', 'middle')[i % 3]
        ly = {'cover': depth + 45, 'wall box': depth - 5, 'middle': 0}[how]
        lx = (i - len(men) / 2) * 70.0
        u.set_actor_location(unreal.Vector(x + lx, ly, ground(game_world(), x + lx, 2200) + 95), False, True)
        row.append((u, how))
    squads = [q for q in unreal.GameplayStatics.get_all_actors_of_class(game_world(), unreal.SquadController)
              if q.get_component_by_class(unreal.RTSComponent).get_editor_property('owning_player') == 1 and abs(q.get_actor_location().x - x) < 1700]
    S['squads'][key] = dict(men=row, squad=squads[0] if squads else None, house=house, time=house.get_editor_property('SinkTime'), x=x)
    log('%s: %d soldiers seated, squad %s, house %s' % (key, len(row), bool(squads), alive(house)))


def tick_squads():
    p = S['phase']
    if p == 'play' and since() > 14:
        for key in SQUAD_HOUSES:
            seat(key)
        go('seated')
    elif p == 'seated' and since() > 2:
        for key, s in S['squads'].items():
            s['before'] = [u.get_actor_location() for u, _ in s['men']]
            kill(s['house'])
        go('fall')
    elif p == 'fall' and since() > 9:
        for key, s in S['squads'].items():
            s['fallen'] = [u.get_actor_location() if alive(u) else None for u, _ in s['men']]
            s['target'] = unreal.Vector(s['x'], 3300, ground(game_world(), s['x'], 3300))
            s['order'] = str(s['squad'].move_to_location(s['target'], True, unreal.Rotator(0, 0, 90), False)) if alive(s['squad']) else 'no squad'
        go('walk')
    elif p == 'walk' and since() > 25:
        for key, s in S['squads'].items():
            rows = []
            for (u, how), a, b in zip(s['men'], s['before'], s['fallen']):
                if not alive(u):
                    rows.append((how, 'dead'))
                    continue
                here = u.get_actor_location()
                rows.append((how, dict(moved_by_the_fall=round(dist2(a, b)) if b else None, height_after_fall=round(b.z - ground_flat(s)) if b else None,
                                       cm_from_target=round(dist2(here, s['target'])), stuck=dist2(here, s['target']) > 900)))
            stuck = [r[0] for r in rows if r[1] != 'dead' and r[1]['stuck']]
            S['result'][key] = dict(house_gone=not alive(s['house']), order=s['order'], soldiers=rows, stuck=stuck)
            log('%s: %d soldiers, stuck %s  %s' % (key, len(rows), stuck, json.dumps(rows)))
        finish()


def ground_flat(s):
    return ground(game_world(), s['x'], 3300)


# ------------------------------------------------------------------ cost
def place_cost():
    w = editor_world()
    for n, (name, _) in enumerate(SETS):
        x0 = -10000 + n * 5000
        for k, key in enumerate(BERLIN5 if name == 'berlin' else WARSAW5):
            x, y = x0 + (k % 2) * 2200 - 1100, -3200 + (k // 2) * 2600
            a = spawn(cls((BER if name == 'berlin' else WAR) % key), x, y, ground(w, x, y), 90)
            a.set_editor_property('tags', ['FALL_%s_%d' % (name, k)])
    spawn(unreal.CameraActor, 0, 8000, 3000, 0).set_editor_property('tags', ['FALL_CAMERA'])


def tagged(tag):
    found = unreal.GameplayStatics.get_all_actors_with_tag(game_world(), tag)
    return found[0] if found else None


def dust_now():
    n = 0
    for c in unreal.ObjectIterator(unreal.NiagaraComponent):
        try:
            n += c.get_world() == game_world() and c.is_active()
        except Exception:  # noqa: BLE001
            pass
    return n


def tick_cost(delta):
    p = S['phase']
    if p == 'play' and since() > 14:
        for c in ('t.MaxFPS 0', 'r.VSync 0', 't.IdleWhenNotForeground 0', 'ShowFlag.PostProcessMaterial 0'):
            unreal.SystemLibrary.execute_console_command(game_world(), c)
        S['sets'], S['round'] = list(SETS), 0
        for name, share in SETS:                                                        # a first fall of a sixth kind is not needed: berlin runs first and warms the shared effects
            for k in range(5):
                a = tagged('FALL_%s_%d' % (name, k))
                if share and share > 1:
                    for prop in ('DeathHeapsSmall',):
                        a.set_editor_property(prop, list(a.get_editor_property(prop))[::share])
        go('next')
    elif p == 'next':
        if not S['sets']:
            decide()
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
            go('map_load')
            return
        S['set'] = S['sets'].pop(0)
        n = [s[0] for s in SETS].index(S['set'][0])
        eye, look = unreal.Vector(-10000 + n * 5000 + 200, 3600, 3900), unreal.Vector(-10000 + n * 5000, -900, 200)
        cam = tagged('FALL_CAMERA')
        cam.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        cam.set_actor_location(eye, False, True)
        cam.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(eye, look), True)
        unreal.GameplayStatics.get_player_controller(game_world(), 0).set_view_target_with_blend(cam, 0.0)
        go('settle')
    elif p == 'settle' and since() > 6:
        S['frames'], S['killed'], S['dust'] = [], 0, 0
        go('run')
    elif p == 'run':
        t = since()
        S['frames'].append((t, delta * 1000))
        if S['killed'] < 5 and t > 4 + S['killed'] * 0.5:                                # 4 s of rest, then five houses in 2 s
            kill(tagged('FALL_%s_%d' % (S['set'][0], S['killed'])))
            S['killed'] += 1
        if t > 4 and int(t * 2) != S.get('half'):
            S['half'] = int(t * 2)
            S['dust'] = max(S['dust'], dust_now())
        if t > 22:
            part = lambda a, b: sorted(f for x, f in S['frames'] if a <= x < b)  # noqa: E731
            mean = lambda v: round(sum(v) / max(1, len(v)), 2)  # noqa: E731
            fall = part(4, 13)
            S['result'][S['set'][0]] = dict(before_ms=mean(part(0.5, 3.9)), fall_mean_ms=mean(fall), fall_p95_ms=round(fall[int(len(fall) * .95)], 2), worst_ms=round(fall[-1], 2),
                                            after_ms=mean(part(18, 22)), frames=len(fall), effects_at_once=S['dust'])
            log('%s %s' % (S['set'][0], json.dumps(S['result'][S['set'][0]])))
            go('next')


def decide():
    r = S['result']
    extra = {k: v['fall_mean_ms'] - v['before_ms'] for k, v in r.items()}
    best = next((n for n, s in SETS if s and extra[n] <= max(extra['berlin'], 0.3) and r[n]['fall_p95_ms'] <= r['berlin']['fall_p95_ms'] * 1.1), SETS[-1][0])
    json.dump(dict(extra_ms={k: round(v, 2) for k, v in extra.items()}, choice=best, share=dict(SETS)[best], sets=r), open(OUT + 'cost.json', 'w'), indent=1)
    log('extra ms while falling %s -> %s' % ({k: round(v, 2) for k, v in extra.items()}, best))


# ------------------------------------------------------------------ pictures on the real map
def load_warsaw():
    import importlib.util
    sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain')
    import warsaw_common as pc
    unreal.EditorLoadingAndSavingUtils.load_map(pc.MAP_PATH)
    pc.load_layout()
    for a in pc.actors_sub().get_all_level_actors():
        if a.get_actor_label().startswith(('STAND_tenements', 'GREY_tenements')):
            pc.actors_sub().destroy_actor(a)
    path = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/tenements/place.py'
    spec = importlib.util.spec_from_file_location('ten_place', path)
    place = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(place)
    spawn(unreal.CameraActor, 0, 0, 6000, 0).set_editor_property('tags', ['FALL_CAMERA'])
    log('placed on Ger_Warschau: %s' % str(place.run(pc.world()))[:300])
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()


def look_at(house):
    loc, front = house.get_actor_location(), house.get_actor_forward_vector()
    eye, look = loc + front * 2100 + unreal.Vector(0, 0, 2800), loc + unreal.Vector(0, 0, 250)
    cam = S['camera']
    cam.set_actor_location(eye, False, True)
    cam.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(eye, look), True)


def shot(name):
    if not NO_GPU:
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, PICTURES + name + '.png', camera=S['camera'])


def tick_map():
    p = S['phase']
    if p == 'map_load' and since() > 5 and game_world() is None:
        go('busy')
        load_warsaw()
        go('map_wait')
    elif p == 'map_wait' and game_world() is not None and since() > 25:
        w = game_world()
        unreal.GameplayStatics.set_game_paused(w, False)
        for c in ('ShowFlag.PostProcessMaterial 0', 'scalability 3', 'r.ScreenPercentage 100'):
            unreal.SystemLibrary.execute_console_command(w, c)
        S['camera'] = tagged('FALL_CAMERA')
        if S['camera'] is None:
            raise RuntimeError('no camera on the map')
        S['camera'].root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        S['share'] = json.load(open(OUT + 'cost.json'))['share'] if os.path.exists(OUT + 'cost.json') else 1
        S['jobs'] = []
        everything = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor)
        for keys, (x, y) in MAP_HOUSES:
            found = []
            for key in keys:
                found = found or [a for a in everything if a.get_class().get_name().startswith('BP_WAR_House_%s_' % key)]
                if found:
                    break
            if not found:
                log('%s: none on the map' % key)
                continue
            S['jobs'].append((key, min(found, key=lambda a: dist2(a.get_actor_location(), unreal.Vector(x, y, 0)))))
        log('on Ger_Warschau: %s, dust 1/%s' % ([(k, str(a.get_actor_location())) for k, a in S['jobs']], S['share']))
        go('map_next')
    elif p == 'map_wait' and since() > 200:
        log('play mode did not start on Ger_Warschau: pictures on the test map instead')
        S['phase'] = 'done'
        json.dump(dict(log=S['log'], result=S['result']), open(OUT + 'fall_%s.json' % MODE, 'w'), indent=1, default=str)
        unreal.EditorLoadingAndSavingUtils.load_map('/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall')
        os.environ['TEN_TEST'] = 'look'
        test = 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/tenements/war_headless_test.py'
        exec(compile(open(test, encoding='utf8').read(), test, 'exec'), {'__name__': '__main__', '__file__': test})
    elif p == 'map_next':
        if not S['jobs']:
            finish()
            return
        S['job'] = S['jobs'].pop(0)
        house = S['job'][1]
        house.set_editor_property('DeathHeapsSmall', list(house.get_editor_property('DeathHeapsSmall'))[::S['share']])
        S['time'] = house.get_editor_property('SinkTime')
        go('map_settle')
    elif p in ('map_settle', 'map_before', 'map_fall') and S['job']:
        unreal.GameplayStatics.get_player_controller(game_world(), 0).set_view_target_with_blend(S['camera'], 0.0)      # the mission may take the view
        key, house = S['job']
        if p == 'map_settle':
            look_at(house)
            if since() > 14:
                shot(key + '_before')
                go('map_before')
        elif p == 'map_before' and since() > 3:
            S['due'] = [(t, '%s_%ss' % (key, str(t).replace('.', '_'))) for t in TIMES] + [(S['time'] + 10, key + '_10s_after')]
            kill(house)
            S['t0'], S['gone'] = unreal.GameplayStatics.get_time_seconds(game_world()), None
            go('map_fall')
        elif p == 'map_fall':
            t = unreal.GameplayStatics.get_time_seconds(game_world()) - S['t0']
            if S['gone'] is None and not alive(house):
                S['gone'] = round(t, 2)
            if S['due'] and t >= S['due'][0][0]:
                shot(S['due'].pop(0)[1])
            if not S['due'] and t > S['time'] + 13:
                left = [a.get_class().get_name() for a in unreal.GameplayStatics.get_all_actors_of_class(game_world(), unreal.Actor) if 'BP_WAR_Remnant' in a.get_class().get_name()]
                S['result']['map_' + key] = dict(sink_time=S['time'], house_removed_at=S['gone'], remnants_on_map=left)
                log('%s on Ger_Warschau: sink %.1f s, removed at %s, remnants so far %s' % (key, S['time'], S['gone'], left))
                go('map_next')


# ------------------------------------------------------------------ loop
def tick(delta):
    S['t'] += delta
    if S['busy'] or S['phase'] == 'done':
        return
    S['busy'] = True
    try:
        p = S['phase']
        if p == 'load' and S['t'] > 15:
            if MODE == 'map':
                go('map_load')
                return
            (place_squads if MODE == 'squads' else place_cost)()
            unreal.SystemLibrary.execute_console_command(editor_world(), 'RebuildNavigation')
            go('nav')
        elif p == 'nav' and since() > 8:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            go('wait')
        elif p == 'wait':
            if game_world() is not None:
                unreal.GameplayStatics.set_game_paused(game_world(), False)
                go('play')
            elif since() > 150:
                log('play never started')
                finish()
        elif p.startswith('map_') or MODE == 'map':
            tick_map()
        elif MODE == 'squads':
            tick_squads()
        else:
            tick_cost(delta)
        if S['t'] > 1000 and S['phase'] != 'done':
            log('timeout in ' + S['phase'])
            finish()
    except Exception as error:  # noqa: BLE001
        import traceback
        log('ERROR %r %s' % (error, traceback.format_exc()[-500:]))
        finish()
    finally:
        S['busy'] = False


unreal.register_slate_post_tick_callback(tick)
log('loaded, mode ' + MODE)

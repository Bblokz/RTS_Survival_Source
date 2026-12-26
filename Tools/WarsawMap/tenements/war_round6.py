"""One picture and measuring job on the SAVED Ger_Warschau (nothing is placed by place.py, nothing is ever saved). Ends by itself, at the latest after LIMIT s.
  1. a street with the low fronts (Line pieces), usual and widest zoom, view to the west like the game camera
  2. cost: five houses fall within 2 s in one view. Berlin ruins, then Warsaw houses with all, 1/2 and 1/3 of the dust points. All groups stand
     in the same place, the others hidden, so the view is the same. The first variant that costs no more than Berlin is the choice.
  3. one tall house with a roof falls with that dust: pictures at 1.0, 2.4, 5.0 s and 10 s after it is under
Start: ten_round6.sh (Development editor). Rehearsal on the test map without graphics: R6_MAP=test ten_round6.sh -nullrhi
Cost alone, on the quiet test map: R6_MAP=test R6_ONLY=cost ten_round6.sh, result cost.json. No choice when the resting times differ by more than 20 % or lie above 60 ms.
Results: Saved/Warsaw/tenements/test/round6/ (PNGs, result.json; rehearsals write rehearsal_*.json)
"""
import json
import math
import os
import sys
import time

import unreal

TOOLS = 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/tenements/test/round6/'
os.makedirs(OUT, exist_ok=True)
TEST = os.environ.get('R6_MAP') == 'test'
MAP = '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall' if TEST else '/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau'
NO_GPU = 'nullrhi' in unreal.SystemLibrary.get_command_line().lower()
sys.path.insert(0, TOOLS + 'terrain')
if NO_GPU:
    import warsaw_common
    warsaw_common.without_graphics()
WAR = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Tenements/Blueprints/BP_WAR_House_%s'
BER = '/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_%s'
BERLIN5 = ['B7_WallCore', 'E3_CoreRow', 'E2_Courtyard', 'E7_HalfHouse_A', 'E5_Shell1St_A']
WARSAW5 = ['T16A', 'T12C', 'O65A', 'P16A', 'T10B']
GROUPS = [('warm_berlin', BER, BERLIN5[:1], 1), ('berlin', BER, BERLIN5, 1), ('warsaw_all', WAR, WARSAW5, 1), ('warsaw_half', WAR, WARSAW5, 2), ('warsaw_third', WAR, WARSAW5, 3)]
COST_ONLY = os.environ.get('R6_ONLY') == 'cost'                              # no pictures; every variant twice, in alternating order
if COST_ONLY:
    GROUPS = GROUPS[:1] + [(n + r, f, k, s) for r in ('', '_2') for n, f, k, s in GROUPS[1:]]
RESULT = ('rehearsal_' if NO_GPU else '') + ('cost.json' if COST_ONLY else 'result.json')
TALL = ('TC12A', 'T10A', 'T16A', 'T12A', 'T10B')
STREET = unreal.Vector(-24500, -17700, 0)                                    # Marszalkowska
LIMIT = 480.0
S = dict(phase='load', t=0.0, mark=0.0, log=[], result=dict(map=MAP), busy=False)


def log(m):
    S['log'].append('%.1f %s' % (S['t'], m))
    unreal.log('WAR_TEN_R6 ' + m)


def finish():
    S['phase'] = 'done'
    json.dump(dict(log=S['log'], result=S['result']), open(OUT + RESULT, 'w'), indent=1, default=str)
    unreal.SystemLibrary.quit_editor()


def go(phase):
    S['phase'], S['mark'] = phase, S['t']


def ed_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def console(w, *commands):
    for c in commands:
        unreal.SystemLibrary.execute_console_command(w, c)


def alive(a):
    try:
        return a is not None and unreal.SystemLibrary.is_valid(a)
    except Exception:  # noqa: BLE001
        return False


def flat(a, b):
    return math.hypot(a.x - b.x, a.y - b.y)


def height(w, x, y):
    hit = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit and hit.to_tuple()[0] else None


def spawn(cls, x, y, z, yaw, tag):
    a = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(cls, unreal.Vector(x, y, z), unreal.Rotator(0, 0, yaw))
    a.set_editor_property('tags', [tag])
    return a


def bp(path):
    return unreal.load_class(None, '%s.%s_C' % (path, path.rsplit('/', 1)[1]))


# ------------------------------------------------------------------ before play
def fronts(w):
    """World places of all building-line pieces."""
    out = []
    for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor):
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            m = c.get_editor_property('static_mesh')
            if m is None or not m.get_name().startswith('SM_WAR_Line_'):
                continue
            if isinstance(c, unreal.InstancedStaticMeshComponent):
                for i in range(c.get_instance_count()):
                    t = c.get_instance_transform(i, True)
                    t = t[1] if isinstance(t, tuple) else t
                    out.append((m.get_name(), t.translation))
            else:
                out.append((m.get_name(), c.get_world_location()))
    return out


def free_ground(w, near):
    """The nearest flat place of 60 x 80 m without anything on it."""
    base = height(w, near.x, near.y) or 0.0
    spots = sorted(((math.hypot(i, j), i, j) for i in range(-12, 13) for j in range(-12, 13)))
    best = None
    for _, i, j in spots:
        x, y = near.x + i * 1500, near.y + j * 1500
        zs = [height(w, x + a, y + b) for a in range(-2400, 2401, 800) for b in range(-3200, 3201, 800)]
        if None in zs or abs(zs[len(zs) // 2] - base) > 400:
            continue
        spread = max(zs) - min(zs)
        if best is None or spread < best[0]:
            best = (spread, x, y, sorted(zs)[len(zs) // 2])
        if spread < 60:
            break
    return best


def prepare():
    unreal.EditorLoadingAndSavingUtils.load_map(MAP)
    w = ed_world()
    if TEST:                                                                 # a stand-in street for the rehearsal
        for k in range(4):
            a = spawn(unreal.StaticMeshActor, -9000 + k * 1300, 4000, height(w, -9000 + k * 1300, 4000) or 0, 90, 'x')
            a.static_mesh_component.set_static_mesh(unreal.load_asset(WAR.rsplit('/', 2)[0] + '/Line/SM_WAR_Line_Front12_' + 'AB'[k % 2]))
        spawn(bp(WAR % 'T10A'), 0, 9000, height(w, 0, 9000) or 0, 90, 'x')
    line = fronts(w)
    near = [p for _, p in line if flat(p, STREET) < 9000] or [p for _, p in line]
    S['street'] = max(near, key=lambda p: sum(flat(p, q) < 3000 for q in near)) if near else STREET
    S['result']['low_fronts_on_map'], S['result']['low_fronts_in_view'] = len(line), sum(flat(S['street'], q) < 3000 for _, q in line)
    spread, x, y, z = free_ground(w, S['street'])
    S['ground'] = unreal.Vector(x, y, z)
    log('%d low fronts, street view at %s, test ground at (%d, %d), uneven by %d cm' % (len(line), S['street'].to_tuple(), x, y, spread))
    for name, folder, keys, _share in GROUPS:
        for k, key in enumerate(keys):
            spawn(bp(folder % key), x - 1300 + (k // 2) * 2600 - 1300, y + (k % 2) * 2200 - 1100, z, 0, 'R6_%s_%d' % (name, k))
    spawn(unreal.CameraActor, x, y, z + 6000, 0, 'R6_CAMERA')
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()


# ------------------------------------------------------------------ in play
def tagged(tag):
    found = unreal.GameplayStatics.get_all_actors_with_tag(world(), tag)
    return found[0] if found else None


def aim(at, arm, pitch, yaw):
    back, a = arm * math.cos(math.radians(pitch)), math.radians(yaw)
    S['camera'].set_actor_location(unreal.Vector(at.x - back * math.cos(a), at.y - back * math.sin(a), at.z + arm * math.sin(math.radians(pitch))), False, True)
    S['camera'].set_actor_rotation(unreal.Rotator(roll=0, pitch=-pitch, yaw=yaw), True)


def shot(name):
    if not NO_GPU:
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + name + '.png', camera=S['camera'])
    log('picture ' + name)


def kill(actor):
    unreal.GameplayStatics.apply_damage(actor, 1.0e7, None, None, unreal.DamageType)


def show(actor, on):
    actor.set_actor_hidden_in_game(not on)


def start_play():
    w = world()
    unreal.GameplayStatics.set_game_paused(w, False)
    console(w, 'scalability 3', 'ShowFlag.PostProcessMaterial 0', 't.MaxFPS 1000', 'r.VSync 0', 't.IdleWhenNotForeground 0')
    S['camera'] = tagged('R6_CAMERA')
    S['camera'].root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    S['groups'] = {}
    for name, _f, keys, share in GROUPS:
        S['groups'][name] = [tagged('R6_%s_%d' % (name, k)) for k in range(len(keys))]
        for a in S['groups'][name]:
            show(a, False)
            if share > 1:
                a.set_editor_property('DeathHeapsSmall', list(a.get_editor_property('DeathHeapsSmall'))[::share])
    everything = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor)
    S['house'] = None
    for key in TALL:
        found = [a for a in everything if a.get_class().get_name().startswith('BP_WAR_House_%s_' % key) and not any(str(t).startswith('R6_') for t in a.get_editor_property('tags'))]
        if found:
            S['house'], S['result']['collapse_house'] = min(found, key=lambda a: flat(a.get_actor_location(), S['street'])), key
            break
    s = unreal.Vector(S['street'].x, S['street'].y, S['ground'].z if TEST else S['street'].z)
    S['views'] = [('street_usual', s, 3500, 55, -90), ('street_widest', s, 6000, 58, -90)]
    aim(*S['views'][0][1:])
    log('play has started, house for the pictures: %s' % S['result'].get('collapse_house'))


def dust_now():
    n = 0
    for c in unreal.ObjectIterator(unreal.NiagaraComponent):
        try:
            n += c.get_world() == world() and c.is_active()
        except Exception:  # noqa: BLE001
            pass
    return n


def next_group():
    if not S['todo']:
        r = {}
        for name in ('berlin', 'warsaw_all', 'warsaw_half', 'warsaw_third'):
            runs = [v for k, v in S['result']['cost'].items() if k in (name, name + '_2')]
            r[name] = {key: sum(v[key] for v in runs) / len(runs) for key in ('rest_ms', 'fall_mean_ms', 'fall_p95_ms')}
        extra = {k: round(v['fall_mean_ms'] - v['rest_ms'], 2) for k, v in r.items()}
        S['result']['extra_ms_while_falling'] = extra
        rests = [v['rest_ms'] for k, v in S['result']['cost'].items() if not k.startswith('warm')]
        S['result']['valid'] = max(rests) <= 1.2 * min(rests) and max(rests) <= 60.0                                             # the same view must cost the same at rest
        S['result']['choice'] = next((k for k in ('warsaw_all', 'warsaw_half', 'warsaw_third') if extra[k] <= max(extra['berlin'], 0.3) and r[k]['fall_p95_ms'] <= r['berlin']['fall_p95_ms'] * 1.1),
                                     'none is as cheap as Berlin') if S['result']['valid'] else 'REFUSED: resting times %s ms' % rests
        log('extra ms %s, choice %s' % (extra, S['result']['choice']))
        if COST_ONLY:
            finish()
            return
        if S['house'] is None:
            log('no tall house on the map')
            finish()
            return
        share = {'warsaw_half': 2, 'warsaw_third': 3}.get(S['result']['choice'], 1)
        S['house'].set_editor_property('DeathHeapsSmall', list(S['house'].get_editor_property('DeathHeapsSmall'))[::share])
        loc, yaw = S['house'].get_actor_location(), S['house'].get_actor_rotation().yaw
        aim(unreal.Vector(loc.x, loc.y, loc.z + 250), 3500, 53, yaw + 180)                                                      # from its street side
        go('house')
        return
    S['group'] = S['todo'].pop(0)
    for a in S['groups'][S['group']]:
        show(a, True)
    S['frames'], S['killed'], S['dust'], S['dust_at'] = [], 0, 0, 0
    aim(unreal.Vector(S['ground'].x, S['ground'].y, S['ground'].z), 5200, 58, -90)
    go('rest')


def tick(_delta):
    now = time.perf_counter()                                                # Slate reports at most 125 ms per frame, so the real clock
    delta, S['clock'] = now - S.get('clock', now), now
    S['t'] += delta
    if S['busy'] or S['phase'] == 'done':
        return
    S['busy'] = True
    try:
        p, since = S['phase'], S['t'] - S['mark']
        if p == 'load' and S['t'] > 8:
            prepare()
            go('wait')
        elif p == 'wait' and world() is not None and since > 15:
            start_play()
            go('settle')
        elif p in ('settle', 'view', 'house', 'fall', 'rest', 'run'):
            unreal.GameplayStatics.get_player_controller(world(), 0).set_view_target_with_blend(S['camera'], 0.0)              # the mission may take the view
            if p == 'settle' and since > (10 if NO_GPU else 60):
                unreal.AutomationLibrary.finish_loading_before_screenshot()
                go('view')
                if COST_ONLY:
                    S['todo'], S['result']['cost'] = [g[0] for g in GROUPS], {}
                    next_group()
            elif p == 'view' and since > 8:
                shot(S['views'].pop(0)[0])
                if S['views']:
                    S['later'] = S['views'][0]
                go('gap')
            elif p == 'house' and since > 12:
                S['due'], S['t0'] = [(1.0, 'fall_1_0s'), (2.4, 'fall_2_4s'), (5.0, 'fall_5_0s'), (S['house'].get_editor_property('SinkTime') + 10, 'fall_10s_after')], unreal.GameplayStatics.get_time_seconds(world())
                kill(S['house'])
                go('fall')
            elif p == 'fall':
                t = unreal.GameplayStatics.get_time_seconds(world()) - S['t0']
                if S['due'] and t >= S['due'][0][0]:
                    shot(S['due'].pop(0)[1])
                    S['last'] = S['t']
                if not S['due'] and S['t'] - S['last'] > 3:
                    S['result']['collapse_house_gone'] = not alive(S['house'])
                    finish()
            elif p == 'rest' and since > 6:
                go('run')
            elif p == 'run':
                S['frames'].append((since, delta * 1000))
                group = S['groups'][S['group']]
                if S['killed'] < len(group) and since > 3 + S['killed'] * 0.45:
                    kill(group[S['killed']])
                    S['killed'] += 1
                if since > 3 and int(since) != S['dust_at']:                  # once a second: the search itself costs time, the same for every group
                    S['dust_at'] = int(since)
                    S['dust'] = max(S['dust'], dust_now())
                if since > 12:
                    rest, fall = [sorted(f for x, f in S['frames'] if a <= x < b) for a, b in ((0.3, 3.0), (3.0, 12.0))]
                    S['result']['cost'][S['group']] = dict(rest_ms=round(sum(rest) / len(rest), 2), fall_mean_ms=round(sum(fall) / len(fall), 2), fall_median_ms=round(fall[len(fall) // 2], 2),
                                                           fall_p95_ms=round(fall[int(len(fall) * .95)], 2), worst_ms=round(fall[-1], 2), frames=len(fall), effects_at_once=S['dust'])
                    log('%s %s' % (S['group'], json.dumps(S['result']['cost'][S['group']])))
                    for a in unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.Actor):                       # clear the ground for the next group
                        name = a.get_class().get_name()
                        if (a in group or 'BP_WAR_Remnant' in name or 'CoverHeap' in name) and flat(a.get_actor_location(), S['ground']) < 5500:
                            show(a, False)
                    next_group()
        elif p == 'gap' and since > 4:
            if S['views']:
                aim(*S['later'][1:])
                go('view')
            else:
                S['todo'], S['result']['cost'] = [g[0] for g in GROUPS], {}
                next_group()
        if S['phase'] != 'done' and S['t'] > LIMIT:
            log('time is up in ' + S['phase'])
            finish()
    except Exception as error:  # noqa: BLE001
        import traceback
        log('ERROR %r %s' % (error, traceback.format_exc()[-600:]))
        finish()
    finally:
        S['busy'] = False


unreal.register_slate_post_tick_callback(tick)
log('loaded, map ' + MAP)

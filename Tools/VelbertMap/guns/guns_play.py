"""Logic test in play on RTS_ToCopySmall (in memory, never saved, no graphics): states, repeats, wrong number, before BeginPlay, capture, shells, navigation, free pads.
KIND=ue MAP=<small map> sh gpu.sh guns_play.py play      -> V:/RR_Velbert/guns/test/result.json"""
import json
import math
import os
import sys
import traceback

import unreal

sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain', 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain']
import warsaw_common  # noqa: E402
warsaw_common.without_graphics()
HOME = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Guns/BP_VEL_'
OUT, V, GS = 'V:/RR_Velbert/guns/', unreal.Vector, unreal.GameplayStatics
os.makedirs(OUT + 'test', exist_ok=True)
S = dict(phase='load', t=0.0, mark=0.0, busy=False, step=0, results=[], a={})
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
SQUAD = '/Game/RTS_Survival/Blueprints/Squads/Ger/T2/PanzerGrenadiers/Squad_Ger_PanzerGrenadiers'
SPOT = {'ControlBunker': (0, -7000, 110), 'ObservationPost': (0, 7000, 10), 'GunPlace_1': (0, 0, 0), 'GunPlace_2': (-6000, 0, 0), 'GunPlace_3': (6000, 0, 0), 'GUN_Searchlight': (-6000, 7000, 30), 'GUN_GeneratorTruck': (-6000, -7000, 0)}


def log(m):
    unreal.log_warning('VELGUNS ' + m)


def check(name, ok, info=''):
    S['results'].append((name, bool(ok), str(info)))
    log('%s %s %s' % ('PASS' if ok else 'FAIL', name, info))


def ground(w, x, y):
    h = unreal.SystemLibrary.line_trace_single(w, V(x, y, 20000), V(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return h.to_tuple()[4].z if h and h.to_tuple()[0] else 0.0


def place():
    sub, w = unreal.get_editor_subsystem(unreal.EditorActorSubsystem), ues.get_editor_world()
    for k, (x, y, yaw) in SPOT.items():
        a = sub.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(HOME + k), V(x, y, ground(w, x, y)), unreal.Rotator(0, 0, yaw))
        a.set_editor_property('tags', ['T_' + k])
        if k in ('ControlBunker', 'ObservationPost'):                                        # real infantry for the real capture order
            q = sub.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(SQUAD), V(x - 2500, y, ground(w, x - 2500, y) + 100), unreal.Rotator(0, 0, 0))
            q.set_editor_property('tags', ['T_Squad_' + k])


def channels():
    """Trace types by number: 1 sight, 4 weapons of the player, 5 weapons of the enemy. Python hides the project's own ones: they are taken by value if it lets us, otherwise sight alone (our meshes block it, so it is the strictest)."""
    out = {1: unreal.TraceTypeQuery.TRACE_TYPE_QUERY1}
    for n in (4, 5):
        for make in (lambda: getattr(unreal.TraceTypeQuery, 'TRACE_TYPE_QUERY%d' % n), lambda: unreal.TraceTypeQuery.cast(n - 1), lambda: unreal.TraceTypeQuery(n - 1)):
            try:
                out[n] = make()
                break
            except Exception:  # noqa: BLE001
                continue
    return out


def shots(w, tag):
    """The three gun places alone, in the editor world: what stops a shot. Rows: from above on the pads as the command Nets of the mission does, flat on the pads, out of the pads as the howitzer fires, down on the roofs."""
    sub, out, types = unreal.get_editor_subsystem(unreal.EditorActorSubsystem), {}, channels()
    log('trace types %s' % types)
    for t in ('GunPlace_1', 'GunPlace_2', 'GunPlace_3'):
        x, y, _yaw = SPOT[t]
        a = sub.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(HOME + t), V(x, y, ground(w, x, y)), unreal.Rotator(0, 0, 0))
        pads = a.call_method('GetPadTransforms')
        log('%s profile %s' % (t, [(n, str(part(a, n).get_collision_profile_name())) for n in P3 + ('BaseMesh', 'BanksMesh')]))
        for name, on in (('sound', ('SoundMesh', 'EmptyMesh')), ('in use', ('SoundMesh', 'InUseMesh')), ('destroyed', ('DestroyedMesh',))):
            for n in P3:
                part(a, n).set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS if n in on else unreal.CollisionEnabled.NO_COLLISION)
            lines = []
            for i, q in enumerate(pads):
                c, yaw = q.translation, q.rotation.rotator().yaw
                aim = V(c.x, c.y, c.z + 150)
                for k in range(16):
                    r = math.radians(22.5 * k)
                    if k % 2 == 0:
                        lines.append(('above', (i, k), V(c.x + 3500 * math.cos(r), c.y + 3500 * math.sin(r), c.z + 2200), aim))
                    lines.append(('flat', (i, k), V(c.x + 4000 * math.cos(r), c.y + 4000 * math.sin(r), c.z + 200), aim))
                for up in (10, 20, 30, 45, 65):
                    for side in (-40, -20, 0, 20, 40):
                        r, e = math.radians(yaw + side), math.radians(up)
                        lines.append(('fire', (i, up, side), V(c.x, c.y, c.z + 180), V(c.x + 6000 * math.cos(r) * math.cos(e), c.y + 6000 * math.sin(r) * math.cos(e), c.z + 180 + 6000 * math.sin(e))))
            o, e_, _ = unreal.SystemLibrary.get_component_bounds(part(a, on[0]))
            for i in range(60):
                for j in range(60):
                    px, py = o.x + e_.x * (i - 29.5) / 30, o.y + e_.y * (j - 29.5) / 30
                    lines.append(('roof', (i, j), V(px, py, o.z + e_.z + 100), V(px, py, o.z - e_.z)))
            for kind, key, p, q in lines:
                for channel in tuple(types):                        # seen by, weapons of the player, weapons of the enemy
                    for full in (False, True):
                        h = unreal.SystemLibrary.line_trace_single(w, p, q, types[channel], full, [], unreal.DrawDebugTrace.NONE, True)
                        r = h.to_tuple() if h else (False,)
                        what = 'free'
                        if r[0] and r[9] == a:
                            c, mat = r[10], None
                            if full:
                                mat = c.get_material_from_collision_face_index(r[15])
                                mat = mat[0] if isinstance(mat, tuple) else mat
                            what = c.get_name() + ('/' + mat.get_name() if mat else '')
                        out['%s %s %s %s ch%d %s' % (t, name, kind, key, channel, 'complex' if full else 'simple')] = what
        a.destroy_actor()
    json.dump(out, open(OUT + 'test/shots_%s.json' % tag, 'w'), indent=0)
    return out


def warm(w, on):
    """Meshes build their collision in the background and get it at a later tick: stand all three places up for a while before anything is measured. Shots in the first frame hit nothing at all."""
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if on:
        S['warm'] = [sub.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(HOME + t), V(SPOT[t][0], SPOT[t][1], 0), unreal.Rotator(0, 0, 0)) for t in ('GunPlace_1', 'GunPlace_2', 'GunPlace_3')]
    else:
        for a in S.pop('warm'):
            sub.destroy_actor(a)


def new_flags():
    """The collision flags of ue_build.py step nets, only in memory."""
    sms, names = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem), ('Place1_Sound', 'Place3_Sound')
    for n in names:
        mesh = unreal.load_asset('/Game/RTS_Survival/Blueprints/Environment/Velbert/Guns/Meshes/SM_VEL_GUN_' + n)
        slots = [str(m.get_editor_property('material_slot_name')) for m in mesh.get_editor_property('static_materials')]
        for lod in range(mesh.get_num_lods()):
            for i in range(mesh.get_num_sections(lod)):
                sms.enable_section_collision(mesh, not slots[sms.get_lod_material_slot(mesh, lod, i)].endswith('_Net'), lod, i)
        log('flags %s %s' % (n, [[(slots[sms.get_lod_material_slot(mesh, lod, i)][10:], sms.is_section_collision_enabled(mesh, lod, i)) for i in range(mesh.get_num_sections(lod))] for lod in range(mesh.get_num_lods())]))


def compare(w, old):
    new = shots(w, 'new')
    for kind in ('above', 'flat', 'fire', 'roof'):
        keys = [k for k in old if ' %s (' % kind in k]
        change = {}
        for k in keys:
            if old[k] != new[k]:
                r = '%s %s: %s -> %s' % (k.split(' %s ' % kind)[0], k.split()[-1], old[k], new[k])
                change[r] = change.get(r, 0) + 1
        stops = lambda d: (sum(d[k] != 'free' for k in keys), sum('Net' in d[k] for k in keys))
        log('SHOTS %s: %d lines, stopped old %s new %s (all, by nets), changed %s' % (kind, len(keys), stops(old), stops(new), change))
        if kind != 'roof':
            check('shots %s: no net stops one' % kind, stops(new)[1] == 0, stops(new))
            check('shots %s: as before' % kind, not change, change)
    for state_ in ('sound', 'in use', 'destroyed'):                                          # control: the lines down on the roofs must hit something, before and after
        for t in ('GunPlace_1', 'GunPlace_2', 'GunPlace_3'):
            for tag, d in (('old', old), ('new', new)):
                rows = {}
                for k in d:
                    if k.startswith('%s %s roof' % (t, state_)) and k.endswith('ch4 complex'):
                        rows[d[k]] = rows.get(d[k], 0) + 1
                log('ROOF %s %s %s %s' % (tag, t, state_, rows))
                check('control: roof lines hit %s %s %s' % (tag, t, state_), sum(n for q, n in rows.items() if q != 'free') > 50, rows)


state = lambda a: a.call_method('GetVelbertState')  # noqa: E731
setst = lambda a, s, i: a.call_method('SetVelbertState', args=(s, i))  # noqa: E731


def part(a, n):
    return next(c for c in a.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == n)


def shown(a, names):
    out = []
    for n in names:
        c = part(a, n)
        solid = c.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION
        if c.is_visible() != solid:
            check('look and collision agree: ' + n, False, (c.is_visible(), solid))
        out.append(c.is_visible())
    return tuple(out)


def lights(a):
    return sum(1 for c in a.get_components_by_class(unreal.PointLightComponent) if c.is_visible())


def on_nav(w, p, reach=25):
    r = unreal.NavigationSystemV1.project_point_to_navigation(w, p, None, None, V(reach, reach, 120))
    return bool(r[0]) if isinstance(r, tuple) else r is not None and r is not False


def nav_count(w, a):
    cut = tot = 0
    for b in a.get_components_by_class(unreal.BoxComponent):
        if b.get_editor_property('can_ever_affect_navigation'):
            c = b.get_world_location()
            tot += 1
            cut += not on_nav(w, V(c.x, c.y, a.get_actor_location().z + 20), 5)
    return cut, tot


def path_ok(w, p, q):
    r = unreal.NavigationSystemV1.find_path_to_location_synchronously(w, p, q)
    return r is not None and r.is_valid() and not r.is_partial()


P3 = ('EmptyMesh', 'InUseMesh', 'DestroyedMesh', 'SoundMesh')
WANT3 = {0: (True, False, False, True), 1: (False, True, False, True), 2: (False, False, True, False)}


def logic(w, el):
    A, k = S['a'], S['step']
    B, T = A['ControlBunker'], A['ObservationPost']

    def nxt():
        S['step'], S['mark'] = k + 1, S['t']
    if k == 0:
        g = unreal.get_default_object(GS)                                                    # navigation follows only changes (DynamicModifiersOnly), and these stood before play: put new ones in their places
        for t in [q for q in A if not q.startswith('Squad')]:
            at, cls = A[t].get_actor_transform(), A[t].get_class()
            A[t].destroy_actor()
            e = g.call_method('BeginDeferredActorSpawnFromClass', args=(w, cls, at, unreal.SpawnActorCollisionHandlingMethod.ALWAYS_SPAWN, None))
            A[t] = g.call_method('FinishSpawningActor', args=(e, at)) or e
        p = A['GunPlace_2'].get_actor_location()
        check('open ground is on the navmesh', on_nav(w, V(p.x - 3500, p.y, ground(w, p.x - 3500, p.y) + 20), 60))
        nxt()
    elif k == 1 and el > 25:
        for t in ('ControlBunker', 'ObservationPost', 'GunPlace_1', 'GunPlace_2', 'GunPlace_3'):
            check('interface ' + t, unreal.SystemLibrary.does_implement_interface(A[t], unreal.VelbertStateful) and state(A[t]) == 0, state(A[t]))
        for t in ('GunPlace_1', 'GunPlace_2', 'GunPlace_3'):
            a = A[t]
            for s in (0, 1, 2, 0, 2, 1, 1, 0):
                setst(a, s, s % 2 == 0)
                if (state(a), shown(a, P3), lights(a)) != (s, WANT3[s], 2 if s == 1 else 0):
                    check('%s state %d' % (t, s), False, (state(a), shown(a, P3), lights(a)))
            setst(a, 7, True)
            check(t + ' all changes, wrong number refused', state(a) == 0 and shown(a, P3) == WANT3[0])
            pads = a.call_method('GetPadTransforms')
            free = 0
            for q in pads:
                c, yaw = q.translation, math.radians(q.rotation.rotator().yaw)
                pts = [(0, 0)] + [(r * math.cos(b), r * math.sin(b)) for r in (150, 300) for b in (0, 1.57, 3.14, 4.71)]
                gz = ground(w, c.x + 0.1, c.y)
                inside = all(on_nav(w, V(c.x + x, c.y + y, ground(w, c.x + x, c.y + y) + 20), 60) for x, y in pts)
                far = V(c.x - 2200 * math.cos(yaw), c.y - 2200 * math.sin(yaw), gz + 20)
                free += inside and path_ok(w, far, V(c.x, c.y, gz + 20))
            check(t + ' pads free and reached from behind', free == len(pads) == 3, '%d of %d' % (free, len(pads)))
            for nd in GS.get_all_actors_of_class(w, unreal.NavigationData):                      # a self-propelled gun drives on the tank meshes
                if not any(q in nd.get_name() for q in ('MediumTank', 'HeavyTank')):
                    continue
                n = 0
                for q in pads:
                    c, yaw = q.translation, math.radians(q.rotation.rotator().yaw)
                    r = unreal.NavigationSystemV1.find_path_to_location_synchronously(w, V(c.x - 2200 * math.cos(yaw), c.y - 2200 * math.sin(yaw), c.z + 20), V(c.x, c.y, c.z + 20), nd)
                    end_ = r.path_points[-1] if r and r.is_valid() and len(r.path_points) else None
                    n += end_ is not None and not r.is_partial() and math.hypot(end_.x - c.x, end_.y - c.y) < 100
                check('%s pads reached on %s' % (t, nd.get_name()), n == len(pads), '%d of %d' % (n, len(pads)))
            cut, tot = nav_count(w, a)
            check(t + ' walls cut the navmesh', cut >= tot * 0.9 and tot > 25, '%d of %d' % (cut, tot))
        for a, t in ((B, 'bunker'), (T, 'post')):
            check(t + ' starts with Shield', state(a) == 0 and shown(a, ('ShieldMesh', 'OursMesh')) == (True, False) and lights(a) == 0)
            setst(a, 1, True)
            check(t + ' checkpoint ours', state(a) == 1 and shown(a, ('ShieldMesh', 'OursMesh')) == (False, True) and lights(a) == 2)
            setst(a, 0, True)
            check(t + ' checkpoint back', state(a) == 0 and lights(a) == 0)
            setst(a, 5, True)
            check(t + ' wrong number refused', state(a) == 0)
            cut, tot = nav_count(w, a)
            check(t + ' cuts the navmesh', cut == tot and tot > 0, '%d of %d' % (cut, tot))
            socks = [s for s in a.get_component_by_class(unreal.StaticMeshComponent).get_all_socket_names()] if False else [n for n in part(a, 'BodyMesh').get_all_socket_names() if 'entrance' in str(n)]
            ok = [on_nav(w, part(a, 'BodyMesh').get_socket_location(n) + V(0, 0, 20), 60) for n in socks]
            check(t + ' entrances reachable', len(ok) == 2 and all(ok), (len(ok), ok))
            holes, body = a.get_component_by_class(unreal.WallHoleDamageComponent), part(a, 'BodyMesh')
            area = 0.0
            for dz in (150, 220):
                start = a.get_actor_location() + V(-3000, 0, dz)
                hit = body.line_trace_component(start, start + V(6000, 0, 0), False, False, False)
                if hit:
                    area += holes.debug_fire_test_hit(hit[0], V(1, 0, 0), 88.0)
            mats = [body.get_material(i).get_name() for i in range(body.get_num_materials())]
            check(t + ' takes shell holes', holes.get_hole_count() > 0 and any('WallHoles' in m for m in mats), (holes.get_hole_count(), round(area, 2), mats))
            GS.apply_damage(a, 50000.0, None, None, unreal.DamageType)
            check(t + ' cannot be destroyed', a.get_editor_property('health') > 1000 and part(a, 'BodyMesh').is_visible(), a.get_editor_property('health'))
        kit = json.load(open(OUT + 'kit.json'))['meshes']
        for t, a_ in [q for q in A.items() if not q[0].startswith('Squad')]:                                                              # hulls must have volume: a flat one imports without a word in the result
            for c in a_.get_components_by_class(unreal.StaticMeshComponent):
                mesh = c.get_editor_property('static_mesh')
                short = mesh.get_name().replace('SM_VEL_GUN_', '') if mesh else ''
                if not kit.get(short, {}).get('hulls') or c.get_collision_enabled() == unreal.CollisionEnabled.NO_COLLISION:
                    continue
                o, e_, _ = unreal.SystemLibrary.get_component_bounds(c)
                n = 0
                for i in range(15):
                    for j in range(15):
                        x, y = o.x + e_.x * (i - 7) / 7.5, o.y + e_.y * (j - 7) / 7.5
                        n += bool(c.line_trace_component(V(x, y, o.z + e_.z + 50), V(x, y, o.z - e_.z), False, False, False))
                check('solid ' + short, n > 0, '%d of 225 rays' % n)
        cls = unreal.load_class(None, HOME + 'GunPlace_2.BP_VEL_GunPlace_2_C')
        g = unreal.get_default_object(GS)
        at = unreal.Transform(V(12000, 12000, 100), unreal.Rotator(0, 0, 0), V(1, 1, 1))
        e = g.call_method('BeginDeferredActorSpawnFromClass', args=(w, cls, at, unreal.SpawnActorCollisionHandlingMethod.ALWAYS_SPAWN, None))
        setst(e, 2, True)
        e = g.call_method('FinishSpawningActor', args=(e, at)) or e
        check('state before BeginPlay stays', state(e) == 2 and shown(e, P3) == WANT3[2], state(e))
        nxt()
        for t in ('ControlBunker', 'ObservationPost'):
            q = A['Squad_' + t]
            try:
                log('squad %s player %s order %s' % (t, q.get_component_by_class(unreal.RTSComponent).call_method('GetOwningPlayer'), q.call_method('CaptureActor', args=(A[t], True))))
            except Exception:  # noqa: BLE001
                check('capture order given to ' + t, False, traceback.format_exc()[-300:])
    elif k == 2 and (el > 90 or (el > 3 and state(B) == 1 and state(T) == 1)):
        for a, t in ((B, 'bunker'), (T, 'post')):
            check(t + ' captured by a squad on order', state(a) == 1 and shown(a, ('ShieldMesh', 'OursMesh')) == (False, True) and lights(a) == 2, '%s after %.0f s' % (state(a), el))
        r = S['results']
        json.dump(r, open(OUT + 'test/result.json', 'w'), indent=1)
        log('RESULT %d of %d passed; failed: %s' % (sum(q[1] for q in r), len(r), [q[0] for q in r if not q[1]]))
        end()


def end():
    S['phase'] = 'done'
    unreal.SystemLibrary.quit_editor()


def step():
    w, p, d = ues.get_game_world(), S['phase'], S['t'] - S['mark']
    if p == 'load' and S['t'] > 15:
        if os.environ.get('VG_NETS') and S.get('new') is None:
            warm(ues.get_editor_world(), True)
            S['phase'], S['mark'] = 'warm', S['t']
            return
        place()
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
        S['phase'], S['mark'] = 'wait', S['t']
    elif p == 'warm' and d > 40:
        ed = ues.get_editor_world()
        warm(ed, False)
        if S.get('old') is None:
            S['old'] = shots(ed, 'old')
            new_flags()
            warm(ed, True)
            S['mark'] = S['t']
        else:
            S['new'] = compare(ed, S['old']) or True
            S['phase'] = 'load'
    elif p == 'wait' and w is not None and d > 25:
        GS.set_game_paused(w, False)
        for a in GS.get_all_actors_of_class(w, unreal.Actor):
            for t in a.get_editor_property('tags'):
                if str(t).startswith('T_'):
                    S['a'][str(t)[2:]] = a
        S['phase'], S['mark'] = 'run', S['t']
    elif p == 'wait' and d > 300:
        raise RuntimeError('play never started')
    elif p == 'run':
        logic(w, d)


def tick(delta):
    S['t'] += delta
    if S['busy'] or S['phase'] == 'done':
        return
    S['busy'] = True
    try:
        step()
    except Exception:  # noqa: BLE001
        log('ERROR ' + traceback.format_exc()[-1200:])
        end()
    finally:
        S['busy'] = False


unreal.register_slate_post_tick_callback(tick)

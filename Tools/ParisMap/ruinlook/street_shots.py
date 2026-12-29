"""Street props of the ParisStreets package as they are now on Coop_Paris: 18 m from two opposite sides and 30 m. Nothing is changed or saved.
LOOK_SHOTS=street_shots.py bash look_pair.sh streets     Out: ruins2/look/pics/<tag>/now_<piece>_<m><side>.png
LOOK_ONLY=kioskburnt,...  only these pieces.   LOOK_OLD=<mesh name>=<old FBX>  afterwards the same places with that FBX, imported into memory only: old_<piece>_...png"""
import math
import os
import sys

import unreal

U = unreal
R = 'D:/UE5Projects/RTS_Survival/'
sys.path.insert(0, R + 'Source/Tools/ParisMap/ruinlook')

OUT = R + 'Saved/Paris/ruins2/look/pics/' + os.environ.get('LOOK_TAG', 'r5') + '/'
ENV = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/'
K = 'SM_Paris_'
# piece, mesh, point to look at (share of the mesh's bounds, 0..1), local directions of the camera (degrees)
SEE = [('bus', K + 'BusFallen', (.5, .5, .5)), ('column', K + 'AdColumn', (.5, .5, .5)), ('columnfallen', K + 'AdColumn_Fallen', (.5, .5, .5)), ('kiosk', K + 'Kiosk', (.5, .5, .5)),
       ('kioskburnt', K + 'Kiosk_Burnt', (.5, .5, .5)), ('metro', K + 'MetroEntrance', (.5, .5, .5)), ('metrobroken', K + 'MetroEntrance_Broken', (.5, .5, .5)),
       ('lamp', K + 'LampSingle', (.5, .5, .5)), ('lampcluster', K + 'LampCluster', (.5, .5, .5))]
ONLY, OLD = [x for x in os.environ.get('LOOK_ONLY', '').split(',') if x], os.environ.get('LOOK_OLD', '')
SEE = [s for s in SEE if not ONLY or s[0] in ONLY]
YAWS = (45, 0, 90, 135, 180, -135, -90, -45)
os.makedirs(OUT, exist_ok=True)
S = dict(t=0.0, mark=0.0, phase='boot', set='now', views=[], all=[])


def parts():
    for a in U.get_editor_subsystem(U.EditorActorSubsystem).get_all_level_actors():
        for c in a.get_components_by_class(U.StaticMeshComponent):
            if c.static_mesh:
                yield c


def places(c):
    if isinstance(c, U.InstancedStaticMeshComponent):
        return [c.get_instance_transform(i, True) for i in range(c.get_instance_count())]
    return [c.get_world_transform()]


def find_views():
    world, by, box = U.get_editor_subsystem(U.UnrealEditorSubsystem).get_editor_world(), {}, {}
    for c in parts():
        n = c.static_mesh.get_name()
        if '/Paris/Streets/' in c.static_mesh.get_path_name():
            by.setdefault(n, []).extend(places(c))
            box[n] = c.static_mesh.get_bounding_box()
    U.log_warning('RUINLOOK PLACED %s' % {k: len(v) for k, v in by.items()})
    out = []
    for name, mesh, at in SEE:
        if mesh not in by:
            U.log_warning('RUINLOOK VIEW %s not on the map' % name)
            continue
        lo, hi = box[mesh].min, box[mesh].max
        look = U.Vector(*[l + (h - l) * k for l, h, k in zip((lo.x, lo.y, lo.z), (hi.x, hi.y, hi.z), at)])
        best = None
        for t in by[mesh][:40]:
            p, free = t.transform_location(look), {}
            for d in YAWS:
                w = t.transform_direction(U.Vector(math.cos(math.radians(d)), math.sin(math.radians(d)), 0))
                n = math.hypot(w.x, w.y) or 1.0
                cams = []
                for m, tilt in ((18, 45), (30, 48)):
                    h, v = m * 100 * math.cos(math.radians(tilt)), m * 100 * math.sin(math.radians(tilt))
                    q = U.Vector(p.x + w.x / n * h, p.y + w.y / n * h, p.z + v)
                    near = U.Vector(p.x + (q.x - p.x) * .2, p.y + (q.y - p.y) * .2, p.z + (q.z - p.z) * .2)
                    if U.SystemLibrary.line_trace_single(world, q, near, U.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], U.DrawDebugTrace.NONE, True) is None:
                        cams.append((m, q, U.MathLibrary.find_look_at_rotation(q, p)))
                if len(cams) == 2:
                    free[d] = cams
            pair = next(((a, b) for a in free for b in free if (a - b) % 360 == 180), None) or (tuple(free)[:1] * 2 if free else None)
            score = 0 if not pair else 1 if pair[0] == pair[1] else 2
            if best is None or score > best[0]:
                best = (score, pair, free)
            if score == 2:
                break
        U.log_warning('RUINLOOK VIEW %s free %s' % (name, best[:2]))
        if best[0]:
            a, b = best[2][best[1][0]], best[2][best[1][1]]
            out += [('%s_18a' % name, a[0][1], a[0][2]), ('%s_18b' % name, b[0][1], b[0][2]), ('%s_30a' % name, a[1][1], a[1][2])]
    return out


def swap():
    from look_meshes import fbx
    name, path = OLD.split('=', 1)
    new, done = fbx(path, '/Temp/ParisStreetsOld', name), 0
    for c in list(parts()):
        if c.static_mesh.get_name() == name and c.static_mesh != new:
            mats = [c.get_material(i) for i in range(c.get_num_materials())]
            c.set_static_mesh(new)
            for i, m in enumerate(mats):
                c.set_material(i, m)
            done += 1
    U.log_warning('RUINLOOK swapped %d components to the old %s' % (done, name))


def tick(delta):
    S['t'] += delta
    if S.get('busy') or S['phase'] == 'done':
        return
    wait, S['busy'] = S['t'] - S['mark'], True

    def go(phase):
        S['phase'], S['mark'] = phase, S['t']
    try:
        ues, les = U.get_editor_subsystem(U.UnrealEditorSubsystem), U.get_editor_subsystem(U.LevelEditorSubsystem)
        if S['phase'] == 'boot' and S['t'] > 10:
            les.load_level('/Game/RTS_Survival/Maps/COOP/Coop_Paris')
            for c in ('ShowFlag.Selection 0', 'r.ScreenPercentage 100', 'scalability 3', 'r.Streaming.PoolSize 4000'):
                U.SystemLibrary.execute_console_command(ues.get_editor_world(), c)
            les.editor_set_game_view(True)
            go('settle')
        elif S['phase'] == 'settle' and wait > 40:
            U.AutomationLibrary.finish_loading_before_screenshot()
            S['all'] = S['all'] or find_views()
            S['views'] = list(S['all'])
            go('aim')
        elif S['phase'] == 'aim' and wait > .5:
            if S['views']:
                S['name'], q, r = S['views'].pop(0)
                ues.set_level_viewport_camera_info(q, r)
                go('warm')
            elif OLD and S['set'] == 'now':
                swap()
                S['set'] = 'old'
                go('settle')
            else:
                go('done')
                U.log_warning('RUINLOOK SHOTS DONE')
                U.SystemLibrary.quit_editor()
        elif S['phase'] == 'warm' and wait > 5:
            U.AutomationLibrary.finish_loading_before_screenshot()
            go('shoot')
        elif S['phase'] == 'shoot' and wait > 3:
            U.AutomationLibrary.take_high_res_screenshot(1920, 1080, OUT + S['set'] + '_' + S['name'] + '.png')
            go('written')
        elif S['phase'] == 'written' and wait > 2:
            go('aim')
    except Exception as error:  # noqa: BLE001
        U.log_warning('RUINLOOK SHOTS FAILED RuntimeError %r' % error)
        go('done')
        U.SystemLibrary.quit_editor()
    finally:
        S['busy'] = False


U.register_slate_post_tick_callback(tick)

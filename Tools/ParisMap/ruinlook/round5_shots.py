"""Quays, boat, metro car, fallen roofs, bridge piers, columns and statues: the saved meshes on Coop_Paris at 18 m and 30 m, then the same places with the
new FBX files, imported into memory only. Nothing is saved.   LOOK_SHOTS=round5_shots.py bash look_pair.sh r5     Out: ruins2/look/pics/<tag>/<before|after>_<piece>_<m>.png"""
import math
import os
import sys

import unreal

U = unreal
R = 'D:/UE5Projects/RTS_Survival/'
sys.path.insert(0, R + 'Source/Tools/ParisMap/ruinlook')
from look_meshes import fbx, slots  # noqa: E402

OUT = R + 'Saved/Paris/ruins2/look/pics/' + os.environ.get('LOOK_TAG', 'r5') + '/'
ENV = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/'
SEINE, INV, ROOF = ENV + 'ParisSeine/FBX/%s.fbx', ENV + 'ParisArcInvalides/FBX/%s.fbx', R + 'Saved/Paris/terrain/roofs/FBX/%s.FBX'
FILES = {'SM_PSeine_' + n: SEINE % ('SM_PSeine_' + n) for n in ('Quay_Plain', 'Quay_A', 'Quay_B', 'Quay_C', 'Quay_Broken', 'Quay_Short', 'ExcursionBoat', 'MetroCar', 'Trunk_A', 'Trunk_B', 'Concorde_Structure')}
FILES.update({'SM_Paris_Inv_' + n: INV % ('SM_Paris_Inv_' + n) for n in ('ColumnDrums_A', 'ColumnDrums_B', 'Statue_A', 'Statue_B')})
FILES.update({'SM_Paris_RoofFall_' + k: ROOF % ('SM_ParisHaus_' + n) for k, n in (('A', 'R1_RoofFall'), ('B', 'R2_RoofTent'), ('C', 'R3_RoofLean'))})
# piece, mesh, point to look at in the mesh (cm), local directions from which the camera may look (yaw of the camera's place, degrees)
SEE = [('quay', 'SM_PSeine_Quay_A', (20, 0, -350), (0, 25, -25)), ('broken', 'SM_PSeine_Quay_Broken', (60, 0, -300), (0, 25, -25)), ('boat', 'SM_PSeine_ExcursionBoat', (0, 0, 100), (90, -90, 60, -60)),
       ('boatend', 'SM_PSeine_ExcursionBoat', (-940, 0, 90), (180, 150, -150)), ('metro', 'SM_PSeine_MetroCar', (650, 0, 200), (0, 180, 30, -30)), ('pier', 'SM_PSeine_Concorde_Structure', None, (90, -90, 65, -65)),
       ('roofa', 'SM_Paris_RoofFall_A', (0, 0, 80), (0, 45, -45, 90, -90, 180)), ('roofc', 'SM_Paris_RoofFall_C', (0, 0, 120), (0, 45, -45, 90, -90, 180)),
       ('drums', 'SM_Paris_Inv_ColumnDrums_A', (0, 0, 50), (90, -90, 45, -45)), ('statuea', 'SM_Paris_Inv_Statue_A', (0, 0, 250), (90, 45, 0, -90, 180)), ('statueb', 'SM_Paris_Inv_Statue_B', (120, -80, 50), (90, 45, 0, -90, 180))]
os.makedirs(OUT, exist_ok=True)
S = dict(t=0.0, mark=0.0, phase='boot', set='before', views=[], all=[])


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
    world, by = U.get_editor_subsystem(U.UnrealEditorSubsystem).get_editor_world(), {}
    for c in parts():
        by.setdefault(c.static_mesh.get_name(), []).extend(places(c))
    U.log_warning('RUINLOOK PLACED %s' % {k: len(by.get(k, [])) for k in FILES})
    out = []
    for name, mesh, at, yaws in SEE:
        best = None
        for t in by.get(mesh, [])[:60]:
            for d in yaws:
                p = t.transform_location(U.Vector(*(at or (730, 450 if d > 0 else -450, -400))))
                w = t.transform_direction(U.Vector(math.cos(math.radians(d)), math.sin(math.radians(d)), 0))
                n = math.hypot(w.x, w.y)
                cams, free = [], 0
                for m, tilt in ((18, 45), (30, 48)):
                    h, v = m * 100 * math.cos(math.radians(tilt)), m * 100 * math.sin(math.radians(tilt))
                    q = U.Vector(p.x + w.x / n * h, p.y + w.y / n * h, p.z + v)
                    cams.append((m, q, U.MathLibrary.find_look_at_rotation(q, p)))
                    near = U.Vector(p.x + (q.x - p.x) * .12, p.y + (q.y - p.y) * .12, p.z + (q.z - p.z) * .12)
                    hit = U.SystemLibrary.line_trace_single(world, q, near, U.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], U.DrawDebugTrace.NONE, True)
                    free += hit is None
                if best is None or free > best[0]:
                    best = (free, cams)
            if best and best[0] == 2:
                break
        if best:
            U.log_warning('RUINLOOK VIEW %s free %d at %s' % (name, best[0], best[1][0][1]))
            out += [('%s_%d' % (name, m), q, r) for m, q, r in best[1]]
    return out


def swap():
    new, done = {}, 0
    for name, path in FILES.items():
        new[name] = fbx(path, '/Temp/ParisRound5', name)
    for c in list(parts()):
        m = c.static_mesh
        n = new.get(m.get_name())
        if n and m != n:
            own, mats = slots(m), [c.get_material(i) for i in range(c.get_num_materials())]
            c.set_static_mesh(n)
            for i, s in enumerate(slots(n)):
                c.set_material(i, mats[own.index(s)])
            done += 1
    U.log_warning('RUINLOOK swapped %d components, %d meshes' % (done, len(new)))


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
            elif S['set'] == 'before':
                swap()
                S['set'] = 'after'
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

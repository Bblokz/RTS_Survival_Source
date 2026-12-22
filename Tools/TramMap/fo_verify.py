"""Reopen the saved Ger_FrankfurtOder in a throwaway editor (fo_run.sh fo_verify.py) and check the round 1+ build:
kit meshes and dressing present, player start on the plateau, and navmesh routes (ConvoyRouteLibrary, the real
navigation data saved with the map) from the HQ down both ramps, through the town, over the Oder bridge and to every
objective. Writes Saved/TramMap/<FO_TAG>/verify.json; never saves the map. Env FO_TAG (default r1)."""
import json
import os
from pathlib import Path

import unreal as u

ROOT = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
TAG = os.environ.get('FO_TAG', 'r1')
OUT = ROOT / 'Saved/TramMap' / TAG
MAP = '/Game/RTS_Survival/Maps/GerMissions/Ger_FrankfurtOder'
LAY = json.loads((OUT / 'layout.json').read_text())
FEAT = {f['id']: f for f in LAY['features']} if 'features' in LAY else {}
R = {'problems': []}


def zat(x, y):
    import array
    if 'h' not in R:
        a = array.array('H')
        a.frombytes(open(LAY['files']['height'], 'rb').read())
        R['h'] = a
    nx = LAY['landscape']['verts_x']
    x0, y0 = LAY['landscape']['corner']
    i, j = int(round((x - x0) / 100.0)), int(round((y - y0) / 100.0))
    return (R['h'][j * nx + i] - 32768) / 1.28


def check_actors():
    actors = u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors()
    labels = {a.get_actor_label(): a for a in actors}
    meshes = {}
    for a in actors:
        if isinstance(a, u.StaticMeshActor) and a.static_mesh_component.static_mesh:
            n = a.static_mesh_component.static_mesh.get_name()
            if n.startswith('SM_FO_'):
                meshes[n] = meshes.get(n, 0) + 1
    R['kit_meshes'] = meshes
    for need in ('SM_FO_DepotHall', 'SM_FO_OderBridge', 'SM_FO_TramCar', 'SM_FO_TramCar_Burnt', 'SM_FO_QuayWall_00',
                 'SM_FO_RampWall_00', 'SM_FO_ScarpWall_00'):
        if need not in meshes:
            R['problems'].append('missing kit mesh ' + need)
    for name in ('FO_Oder', 'FO_Marienkirche_Nave', 'FO_Marienkirche_Tower'):
        if name not in labels:
            R['problems'].append('missing ' + name)
    folders = {}
    for a in actors:
        f = str(a.get_folder_path()).split('/')
        key = '/'.join(f[:3])
        folders[key] = folders.get(key, 0) + 1
    R['folders'] = folders
    R['actors'] = len(actors)
    R['evidence'] = evidence(actors)
    starts = [a for a in actors if a.get_class().get_name() == 'RTS_PLayerStart_C']
    if len(starts) != 1:
        R['problems'].append('player starts %d' % len(starts))
        return None
    p = starts[0].get_actor_location()
    R['start'] = [p.x, p.y, p.z]
    if p.z < 1790:
        R['problems'].append('start not on the plateau (z %.0f)' % p.z)
    if any(n.startswith('FO_blk_') or n.startswith('FO_DepotBay') for n in labels):
        R['problems'].append('round-0 blocks/depot bays still in the level')
    return starts[0]


def evidence(actors):
    """per owner item: counts read from the saved level"""
    import math
    hq = (1500.0, -33000.0)
    def mesh_name(a):
        c = a.get_component_by_class(u.StaticMeshComponent)
        m = c.static_mesh if c else None
        return m.get_name() if m else ''
    def folder(a):
        return str(a.get_folder_path())
    ev = {}
    # 4: anything decal-like or a flat disc near the HQ wider than 20 m
    big = []
    for a in actors:
        p = a.get_actor_location()
        if math.hypot(p.x - hq[0], p.y - hq[1]) > 6000:
            continue
        if isinstance(a, u.DecalActor):
            s = a.decal.get_editor_property('decal_size') * a.get_actor_scale3d().y
            if max(abs(s.y), abs(s.z)) > 1000:
                big.append(a.get_actor_label())
        n = mesh_name(a).lower()
        if 'circle' in n or 'ring' in n or 'disc' in n or 'radius' in n:
            big.append(a.get_actor_label())
    ev['4_base_circle_candidates'] = big
    forge = [a for a in actors if '/Forge' in folder(a)]
    ev['5_forge'] = dict(total=len(forge),
                         towers=sum(mesh_name(a) == 'SM_WatchTower' for a in forge),
                         trucks=sum(mesh_name(a) == 'SM_MilitaryTruck' for a in forge),
                         fence_or_gate=sum('Fence' in folder(a) or 'Gate' in folder(a) or 'fence' in mesh_name(a).lower()
                                           for a in forge),
                         hedgehogs=sum('Hedgehog' in a.get_class().get_name() for a in forge))
    ev['6_bridge'] = sum(mesh_name(a) == 'SM_FO_OderBridge' for a in actors)
    ev['6_quays'] = sum(mesh_name(a).startswith('SM_FO_QuayWall') for a in actors)
    ev['7_skirt'] = sorted(a.get_actor_label() for a in actors if a.get_actor_label().startswith('FO_SKIRT'))
    ev['7_east_bank_bps'] = sum(1 for a in actors if '/Backdrop' in folder(a) and a.get_actor_location().y > 37000)
    ev['7_backdrop_total'] = sum(1 for a in actors if '/Backdrop' in folder(a))
    ev['8_depot'] = dict(hall=sum(mesh_name(a) == 'SM_FO_DepotHall' for a in actors),
                         trams=sum(mesh_name(a).startswith('SM_FO_TramCar') for a in actors))
    ev['1_hill_walls'] = sum(mesh_name(a).startswith(('SM_FO_RampWall', 'SM_FO_ScarpWall')) for a in actors)
    ev['junctions'] = sum(mesh_name(a).startswith('SM_FO_Jn_') for a in actors)
    ev['town_bps'] = sum(1 for a in actors if '/Town' in folder(a))
    for k, need in (('6_bridge', 1), ('6_quays', 4), ('1_hill_walls', 11), ('junctions', 46)):
        if ev[k] < need:
            R['problems'].append('evidence %s %s < %s' % (k, ev[k], need))
    if big:
        R['problems'].append('large decal/disc near HQ: %s' % big[:5])
    if ev['5_forge']['towers'] < 4 or ev['5_forge']['trucks'] < 1:
        R['problems'].append('forge towers/trucks missing')
    ev['7_sky_dome'] = [a.get_actor_label() for a in actors if a.get_actor_label().startswith('FO_SKY_')]
    if len(ev['7_sky_dome']) != 1:
        R['problems'].append('sky dome missing or duplicated: %s' % ev['7_sky_dome'])
    if len(ev['7_skirt']) < 4:
        R['problems'].append('skirt planes missing')
    if ev['8_depot']['hall'] < 1 or ev['8_depot']['trams'] < 3:      # round 10: the Speicher reuses the hall mesh
        R['problems'].append('depot hall/trams missing')
    return ev


def routes(start):
    hq = (1500.0, -33000.0)
    tests = {
        'tram_ramp_to_depot': [hq, (-2465.0, -24745.0), (-5167.0, -20950.0), (-10500.0, -12500.0)],
        'lane_ramp_to_lane': [hq, (15405.0, -23801.0), (15912.0, -19381.0), (15200.0, -15500.0)],
        'town_to_markt': [(-10500.0, -12500.0), (-3500.0, 500.0)],
        'over_the_bridge': [(8500.0, 29000.0), (9000.0, 36800.0), (9500.0, 40000.0)],
        'to_forge_spawn': [(-3500.0, 500.0), (-8000.0, 26000.0)],
        'to_sub_1': [(-3500.0, 500.0), (-12500.0, -4000.0)],
        'to_sub_2': [(-3500.0, 500.0), (10000.0, 18000.0)],
        'to_g_far': [(9500.0, 40000.0), (11500.0, 38300.0)],
        'to_g_head_n': [(-3500.0, 500.0), (12500.0, 29500.0)],
        'to_g_head_s': [(-3500.0, 500.0), (4800.0, 29800.0)],
        # straight down the face away from the ramps (~85 m as the crow flies): infantry may climb it, tanks may not
        'face_crossing': [(-9000.0, -26800.0), (-9000.0, -18000.0)],
    }
    out = {}
    for name, pts in tests.items():
        vec = [u.Vector(x, y, zat(x, y)) for x, y in pts]
        route, reached = u.ConvoyRouteLibrary.build_navigable_route(start, vec, 800.0, 'FOV_' + name)
        length = u.ConvoyRouteLibrary.get_route_length(route) / 100.0
        out[name] = dict(reached=bool(reached), length_m=round(length, 1))
        if not reached and name != 'face_crossing':
            R['problems'].append('route failed: ' + name)
    R['routes'] = out
    tank_routes()


def navs(world):
    """the project builds one RecastNavMesh per agent (Character, LightTank, MediumTank, HeavyTank); a query with no
    nav data runs on the default (infantry) mesh, where tank filters see no tank blockers"""
    out = {}
    for nav in u.GameplayStatics.get_all_actors_of_class(world, u.RecastNavMesh):
        out.setdefault(next((a for a in ('LightTank', 'MediumTank', 'HeavyTank') if a in nav.get_name()), 'Character'),
                       nav)
    R['nav_data'] = {k: v.get_name() for k, v in out.items()}
    return out


RAMPS = {}


def tank_routes():
    """owner item 1 (hill face, in-engine): the face must be closed to every tank class (BlockAllTanks volumes) while
    the ramps stay open. Uses the game's own tank query filters on the navmesh: a tank path from the face top to the
    face foot must either fail or detour over a ramp (several times the 88 m straight line); the ramp control must pass."""
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    tests = {'face_top_to_foot': ((-9000.0, -26800.0), (-9000.0, -18000.0)),
             'face_top_to_foot_b': ((-13000.0, -27500.0), (-13000.0, -19000.0)),
             'ramp_control_hq_to_depot': ((1500.0, -33000.0), (-12500.0, -13500.0))}   # depot road (not a garden plot)
    RAMPS.update(json.loads((OUT / 'dress.json').read_text()).get('ramps', {}))
    out = {}
    N = navs(world)
    for cls in ('Light', 'Medium', 'Heavy'):
        flt = u.load_class(None, '/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_%sTanks.RTS_NavFilter_%sTanks_C'
                           % (cls, cls))
        for name, (a, b) in tests.items():
            pa, pb = u.Vector(a[0], a[1], zat(*a) + 50.0), u.Vector(b[0], b[1], zat(*b) + 50.0)
            snapped = []
            for p in (pa, pb):
                hit = u.NavigationSystemV1.project_point_to_navigation(world, p, N.get(cls + 'Tank'), None,
                                                                       u.Vector(600.0, 600.0, 2000.0))
                snapped.append(None if hit is None else u.Vector(hit.x, hit.y, hit.z + 50.0))
            pa, pb = snapped[0] or pa, snapped[1] or pb
            path = u.NavigationSystemV1.find_path_to_location_synchronously(world, pa, pb, N.get(cls + 'Tank'), flt)
            pts = list(path.path_points) if path is not None else []
            ln = sum((pts[k + 1] - pts[k]).length() for k in range(len(pts) - 1)) / 100.0 if len(pts) > 1 else 0.0
            end_gap = (pts[-1] - pb).length() / 100.0 if pts else 9999.0
            reached = bool(pts) and not path.is_partial() and end_gap < 5.0
            straight = (pb - pa).length() / 100.0
            out['%s/%s' % (cls, name)] = dict(reached=reached, length_m=round(ln, 1), straight_m=round(straight, 1),
                                               end_gap_m=round(end_gap, 1), points=len(pts),
                                               snapped=[None if p is None else (round(p.x), round(p.y), round(p.z)) for p in snapped],
                                               path=[(round(p.x), round(p.y), round(p.z)) for p in pts])
            if name.startswith('face') and reached:
                # crossing = a level change (over 1.5 m within a segment) away from both ramps; a detour over a ramp is fine
                off = []
                for k in range(len(pts) - 1):
                    p0, p1 = pts[k], pts[k + 1]
                    if abs(p1.z - p0.z) < 150.0:
                        continue
                    for x, y in _samples([p0, p1], 300.0):
                        if all(_poly_dist(x, y, [tuple(q) for q in r['pts']]) > r['half_w'] + 1500.0
                               for r in RAMPS.values()):
                            off.append((round(x), round(y)))
                out['%s/%s' % (cls, name)]['off_ramp_descent'] = off[:8]
                if off or not RAMPS and ln < 2.5 * straight:
                    R['problems'].append('tanks (%s) cross the hill face: %.0f m path, off-ramp at %s' % (cls, ln, off[:3]))
            if name.startswith('ramp') and not reached:
                R['problems'].append('tanks (%s) cannot use the ramps' % cls)
    R['tank_routes'] = out
    tank_reach(world, N)
    trail_routes(world)


def tank_reach(world, N):
    """every vehicle waypoint and every trail mouth (both on streets) must be reachable for each tank class from the
    depot road: the tank blockers (hill strips, trail strips) must not cut the street network into islands"""
    src = (-12500.0, -13500.0)
    pts = {'hq': (1500.0, -33000.0), 'markt': (-3500.0, 500.0), 'bridge_w': (8500.0, 29000.0),
           'bridge_mid': (9000.0, 36800.0), 'bridge_e': (9500.0, 40000.0), 'forge': (-8000.0, 26000.0),
           'sub_1': (-12500.0, -4000.0), 'sub_2': (10000.0, 18000.0), 'g_head_n': (12500.0, 29500.0),
           'g_head_s': (4800.0, 29800.0), 'lane_top': (15405.0, -23801.0), 'lane_foot': (15912.0, -19381.0),
           'lane_end': (15200.0, -15500.0)}
    D = json.loads((OUT / 'dress.json').read_text())
    for tid, t in D.get('trails', {}).items():
        for k, m in zip('ab', t.get('mouths', [])):
            pts['street_at_%s_%s' % (tid, k)] = tuple(m)
    out = {}
    for cls in ('Light', 'Medium', 'Heavy'):
        nav = N.get(cls + 'Tank')
        flt = u.load_class(None, '/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_%sTanks.RTS_NavFilter_%sTanks_C'
                           % (cls, cls))

        def snap(xy):
            p = u.Vector(xy[0], xy[1], zat(*xy) + 50.0)
            hit = u.NavigationSystemV1.project_point_to_navigation(world, p, nav, None, u.Vector(600.0, 600.0, 2000.0))
            return (None, p) if hit is None else (((hit.x - p.x) ** 2 + (hit.y - p.y) ** 2) ** 0.5 / 100.0,
                                                 u.Vector(hit.x, hit.y, hit.z + 50.0))
        _, a = snap(src)
        for name, xy in pts.items():
            off, b = snap(xy)
            path = u.NavigationSystemV1.find_path_to_location_synchronously(world, a, b, nav, flt)
            pp = list(path.path_points) if path is not None else []
            ok = bool(pp) and not path.is_partial() and (pp[-1] - b).length() < 500.0
            ln = sum((pp[k + 1] - pp[k]).length() for k in range(len(pp) - 1)) / 100.0 if len(pp) > 1 else 0.0
            out['%s/%s' % (cls, name)] = dict(reached=ok, length_m=round(ln, 1),
                                              snap_off_m=None if off is None else round(off, 1),
                                              end=(round(pp[-1].x), round(pp[-1].y)) if pp else None)
            if not ok:
                R['problems'].append('tanks (%s) cannot reach %s (snap %s m, path end %s)'
                                     % (cls, name, None if off is None else round(off, 1), out['%s/%s' % (cls, name)]['end']))
    R['tank_reach'] = out


def _seg_dist(px, py, ax, ay, bx, by):
    ux, uy = bx - ax, by - ay
    L2 = ux * ux + uy * uy
    t = 0.0 if L2 < 1e-6 else max(0.0, min(1.0, ((px - ax) * ux + (py - ay) * uy) / L2))
    return ((px - ax - ux * t) ** 2 + (py - ay - uy * t) ** 2) ** 0.5


def _poly_dist(px, py, pts):
    return min(_seg_dist(px, py, *pts[k], *pts[k + 1]) for k in range(len(pts) - 1))


def _samples(pts, step=200.0):
    out = []
    for k in range(len(pts) - 1):
        a, b = pts[k], pts[k + 1]
        n = max(1, int((b - a).length() / step))
        out += [(a.x + (b.x - a.x) * i / n, a.y + (b.y - a.y) * i / n) for i in range(n)]
    if pts:
        out.append((pts[-1].x, pts[-1].y))
    return out


def trail_routes(world):
    """round 10 (owner pick A, rubble trails), by route not just length:
    - infantry reach the far end of every trail; on the enclosed trails (Altstadt, Markt north block) the navmesh path
      keeps to the trail (95 % of samples within 6 m of the centre line); elsewhere no longer than 1.35 x the trail
    - tanks (MediumTanks filter) do not follow an enclosed trail (under 25 % of a tank path within 3 m of it)"""
    D = json.loads((OUT / 'dress.json').read_text())
    flt = u.load_class(None, '/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_MediumTanks.RTS_NavFilter_MediumTanks_C')
    enclosed = ('altstadt', 'markt')
    N = navs(world)
    out = {}
    for tid, t in D.get('trails', {}).items():
        a, b = t['pts'][0], t['pts'][-1]
        pa, pb = u.Vector(a[0], a[1], zat(*a) + 50.0), u.Vector(b[0], b[1], zat(*b) + 50.0)
        row = {'trail_m': t['length_m'], 'district': t['district']}
        for agent, f, nav in (('inf', None, N.get('Character')), ('tank', flt, N.get('MediumTank'))):
            # endpoints on this agent's navmesh? (a failed projection gives an empty path and hides the cause)
            ends = []
            for p in (pa, pb):
                hit = u.NavigationSystemV1.project_point_to_navigation(world, p, nav, None, u.Vector(400.0, 400.0, 2000.0))
                ends.append(None if hit is None else (hit.x, hit.y, hit.z))
            row[agent + '_ends'] = [None if e is None else dict(off_m=round(((e[0] - p.x) ** 2 + (e[1] - p.y) ** 2) ** 0.5
                                                                            / 100.0, 1), dz_m=round((e[2] - p.z) / 100.0, 1))
                                    for e, p in zip(ends, (pa, pb))]
            qa = u.Vector(ends[0][0], ends[0][1], ends[0][2] + 50.0) if ends[0] else pa
            qb = u.Vector(ends[1][0], ends[1][1], ends[1][2] + 50.0) if ends[1] else pb
            path = u.NavigationSystemV1.find_path_to_location_synchronously(world, qa, qb, nav, f)
            pts = list(path.path_points) if path is not None else []
            ln = sum((pts[k + 1] - pts[k]).length() for k in range(len(pts) - 1)) / 100.0 if len(pts) > 1 else 0.0
            gap = (pts[-1] - qb).length() / 100.0 if pts else 9999.0
            sm = _samples(pts)
            d = [_poly_dist(x, y, t['pts']) for x, y in sm]
            row[agent] = dict(reached=bool(pts) and not path.is_partial() and gap < 5.0, length_m=round(ln, 1),
                              within6m=round(sum(v <= 600.0 for v in d) / max(1, len(d)), 2),
                              within3m=round(sum(v <= 300.0 for v in d) / max(1, len(d)), 2))
        out[tid] = row
        inf, tank = row['inf'], row['tank']
        if not inf['reached']:
            R['problems'].append('infantry cannot walk trail %s: %s' % (tid, inf))
        elif t['district'] in enclosed and inf['within6m'] < 0.95:
            R['problems'].append('infantry leave the enclosed trail %s: %s' % (tid, inf))
        elif t['district'] not in enclosed and inf['length_m'] > 1.35 * t['length_m']:
            R['problems'].append('infantry detour on trail %s: %s' % (tid, inf))
        if t['district'] in enclosed and tank['reached'] and tank['within3m'] >= 0.25:
            R['problems'].append('tanks follow the enclosed trail %s: %s' % (tid, tank))
    R['trail_routes'] = out

STATE = {'n': 0}


def tick(dt):
    STATE['n'] += 1
    if STATE.get('done'):
        return
    if os.environ.get('FO_REBUILD') and STATE['n'] == 20:
        u.SystemLibrary.execute_console_command(None, 'RebuildNavigation')
    if STATE['n'] < 90:
        return
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    if u.NavigationSystemV1.is_navigation_being_built(world) and STATE['n'] < 20000:
        return
    R['ticks'] = STATE['n']
    STATE['done'] = True
    try:
        start = check_actors()
        if start is not None:
            routes(start)
    except Exception as ex:  # noqa: BLE001
        R['problems'].append('exception %s' % ex)
    R.pop('h', None)
    (OUT / 'verify.json').write_text(json.dumps(R, indent=1))
    u.log_warning('FO_VERIFY problems %d %s' % (len(R['problems']), R['problems'][:12]))
    u.log_warning('FO_VERIFY routes %s' % json.dumps(R.get('routes')))
    u.log_warning('FO_VERIFY evidence %s' % json.dumps(R.get('evidence')))
    u.unregister_slate_post_tick_callback(STATE['handle'])
    u.EditorPythonScripting.set_keep_python_script_alive(False)
    u.SystemLibrary.quit_editor()


u.EditorLoadingAndSavingUtils.load_map(MAP)
u.EditorPythonScripting.set_keep_python_script_alive(True)
STATE['handle'] = u.register_slate_post_tick_callback(tick)

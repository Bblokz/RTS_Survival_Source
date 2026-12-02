"""Ger_Berlin cemetery wall in PIE (throwaway editor, map never saved): every tank class drives through, infantry not.

Launch (Development editor, same DLL as the owner's):
    BREACH_EXE=UnrealEditor.exe BREACH_SCRIPT=../../BerlinMap/poi/cemetery/cmt_wall_pie_test.py \
    BREACH_MAP=/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin sh Source/Tools/WallChunks/Breach/run_breach_test.sh <run> 900

1. Before play (editor world): a player Luchs, Pz IV and Tiger 12 m outside three wall stretches, each its own lane.
2. PIE, nav settled: every wall piece has its breach set up; paths across a wall stretch per querier (each tank's own
   controller = known side; Character nav + filter, no querier) -> tanks straight through, Character round.
3. Each tank is ordered 7 m inside: it must cross near the straight line and break the piece it crosses.
4. A wall piece on the east side killed by a heavy hit: it must crumble in place (dz 0, visible, no collision, rubble).
Results: Saved/WallChunks/Breach/<run>/result.json + scene-capture PNGs.
"""
import json
import os

import unreal

RUN = os.environ.get('BREACH_RUN', 'cmt_wall')
ROOT = 'D:/UE5Projects/RTS_Survival/Saved/WallChunks/Breach/%s/' % RUN
C = (4300.0, 35000.0)          # cemetery centre (cmt_layout: +X north, +Y east, rel cm)
VEH = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/'
TANKS = {
    'luchs': VEH + 'Ger_Light/PanzerII_Luchs/Ger_Vehicle_PanzerII_Luchs.Ger_Vehicle_PanzerII_Luchs_C',
    'pziv': VEH + 'Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C',
    'tiger': VEH + 'Ger_Heavy/Tiger/Ger_Vehicle_TigerH1.Ger_Vehicle_TigerH1_C',
}
AGENT = {'luchs': 'LightTank', 'pziv': 'MediumTank', 'tiger': 'HeavyTank'}
# lane: (outside rel point, inside rel point); north wall at rel x 3600, west wall at rel y -4000.
LANES = {
    'luchs': ((4800.0, -2200.0), (2900.0, -2200.0)),
    'pziv': ((4800.0, 1300.0), (2900.0, 1300.0)),
    'tiger': ((1200.0, -5200.0), (1200.0, -3300.0)),
}
FILTERS = {a: '/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_%s.RTS_NavFilter_%s_C' % (n, n)
           for a, n in (('Character', 'Characters'), ('LightTank', 'LightTanks'), ('MediumTank', 'MediumTanks'),
                        ('HeavyTank', 'HeavyTanks'))}
WALL_CLASSES = ('BP_CMT_11_GraveWall_A_C', 'BP_CMT_12_GraveWall_B_C', 'BP_CMT_13_GatePost_C')
S = {'phase': 'wait_editor', 't': 0.0, 'mark': 0.0, 'log': [], 'result': {}, 'pics': []}


def log(message):
    S['log'].append('%.1f %s' % (S['t'], message))
    unreal.log('BREACHTEST ' + message)


def finish():
    try:
        os.makedirs(ROOT, exist_ok=True)
        json.dump(dict(log=S['log'], result=S['result']), open(ROOT + 'result.json', 'w'), indent=1, default=str)
    finally:
        unreal.SystemLibrary.quit_editor()
        S['phase'] = 'done'


def ues():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def alive(actor):
    try:
        return actor is not None and unreal.SystemLibrary.is_valid(actor)
    except Exception:  # noqa: BLE001
        return False


def W(p, z=0.0):
    return unreal.Vector(C[0] + p[0], C[1] + p[1], z)


def ground(world, p):
    v = W(p)
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(v.x, v.y, 3000), unreal.Vector(v.x, v.y, -3000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    t = hit.to_tuple()
    return t[4].z if t[0] else 0.0


def building(world):
    """Not probed: NavigationSystemV1.is_navigation_being_built from Python runs on the CDO (engine ensure) and kept
    reporting a build on Ger_Berlin (run cmt_wall1). The phases wait fixed times instead."""
    return False


def walls(world):
    return [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
            if a.get_class().get_name() in WALL_CLASSES]


def nav_data(world):
    out = {}
    for nav in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.RecastNavMesh):
        name = nav.get_name() + ' ' + nav.get_actor_label()
        for agent in FILTERS:
            if agent in name:
                out[agent] = nav
    return out


def path(world, a, b, context, agent):
    navs = S['nav']
    pa = unreal.NavigationSystemV1.project_point_to_navigation(world, a, navs.get(agent), None,
                                                              unreal.Vector(300, 300, 600)) or a
    pb = unreal.NavigationSystemV1.project_point_to_navigation(world, b, navs.get(agent), None,
                                                              unreal.Vector(300, 300, 600)) or b
    try:
        p = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, pa, pb, context,
                                                                         unreal.load_class(None, FILTERS[agent]))
        pts = list(p.get_editor_property('path_points')) if p else []
    except Exception as error:  # noqa: BLE001
        return dict(error=repr(error)[:120])
    if not pts:
        return dict(length=None)
    line = pb - pa
    side = max(abs((pt - pa).cross(line).length() / max(line.length(), 1.0)) for pt in pts)
    length = sum((pts[i + 1] - pts[i]).length() for i in range(len(pts) - 1))
    return dict(length=round(length), straight=round(line.length()), partial=bool(p.is_partial()),
                side_cm=round(side), through=bool(side < 500 and not p.is_partial() and length < line.length() + 600))
    # 500 cm: run cmt_wall3 planned light/medium paths 355 cm off the line (+290 cm long) through the wall,
    # while infantry detoured 6-15 m (+800..1800 cm).


def shoot(name, eye, look):
    capture = S.get('capture')
    if capture is None:
        return
    capture.set_actor_location(eye, False, True)
    capture.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(eye, look), True)
    capture.capture_component2d.capture_scene()
    unreal.RenderingLibrary.export_render_target(ues().get_game_world(), S['rt'], ROOT.rstrip('/'), name + '.png')
    log('picture ' + name)


def lane_eye(key):
    out, inn = LANES[key]
    mid = ((out[0] + inn[0]) / 2, (out[1] + inn[1]) / 2)
    side = (-(inn[1] - out[1]), inn[0] - out[0])      # perpendicular to the lane
    n = max((side[0] ** 2 + side[1] ** 2) ** 0.5, 1.0)
    eye = (mid[0] + side[0] / n * 1500.0, mid[1] + side[1] / n * 1500.0)
    return W(eye, S['z'][key] + 900.0), W(mid, S['z'][key] + 100.0)


def tick(delta):
    S['t'] += delta
    if S['phase'] == 'done' or S.get('busy'):
        return
    S['busy'] = True
    try:
        step()
    except Exception as error:  # noqa: BLE001
        log('ERROR %s: %r' % (S['phase'], error))
        finish()
    finally:
        S['busy'] = False
    if S['t'] > float(os.environ.get('BREACH_LIMIT_S', '850')) and S['phase'] != 'done':
        log('timeout')
        finish()


def step():
    phase = S['phase']
    if phase == 'wait_editor' and S['t'] > 90.0:
        world = ues().get_editor_world()
        if building(world) and S['t'] < 500.0:
            return
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        S['z'] = {}
        for key, cls in TANKS.items():
            out, inn = LANES[key]
            S['z'][key] = ground(world, out)
            yaw = unreal.MathLibrary.find_look_at_rotation(W(out), W(inn)).yaw
            tank = actors.spawn_actor_from_class(unreal.load_class(None, cls), W(out, S['z'][key] + 80.0),
                                                 unreal.Rotator(0, 0, yaw))
            rts = tank.get_component_by_class(unreal.RTSComponent)
            if rts is not None:
                rts.set_editor_property('owning_player', 1)
            tank.set_actor_label('CMTTEST_' + key)
        actors.spawn_actor_from_class(unreal.SceneCapture2D, W((0.0, 0.0), 3000.0))
        log('tanks placed, z %s' % S['z'])
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
        S['phase'], S['mark'] = 'pie', S['t']
    elif phase == 'pie':
        world = ues().get_game_world()
        if world is None or S['t'] - S['mark'] < 60.0:
            return
        unreal.GameplayStatics.set_game_paused(world, False)
        if building(world):
            S['settled'] = None
            return
        S['settled'] = S.get('settled') or S['t']
        if S['t'] - S['settled'] < 10.0:
            return
        S['nav'] = nav_data(world)
        ws = walls(world)
        breach = [w for w in ws if w.get_component_by_class(unreal.WallTankBreachComponent) is not None]
        hole_comps = [w.get_component_by_class(unreal.WallHoleDamageComponent) for w in ws]
        holes_field = [h for h in hole_comps if h is not None
                       and h.get_editor_property('mask_storage') == unreal.WallHoleMaskStorage.FIELD_TEXTURE]
        areas = {}
        for w in ws:
            for c in w.get_components_by_class(unreal.NavModifierComponent):
                a = c.get_editor_property('area_class')
                areas[a.get_name() if a else None] = areas.get(a.get_name() if a else None, 0) + 1
        S['result']['walls'] = dict(count=len(ws), with_breach=len(breach), field_mode=len(holes_field), nav=areas,
                                    navdata=sorted(S['nav']))
        log('walls %s' % S['result']['walls'])
        tanks = {}
        for t in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.TankMaster):
            for key in TANKS:
                if (t.get_actor_location() - W(LANES[key][0], S['z'][key])).length() < 600.0:
                    tanks[key] = t
        S['tanks'] = tanks
        log('tanks in PIE %s' % sorted(tanks))
        capture = min(unreal.GameplayStatics.get_all_actors_of_class(world, unreal.SceneCapture2D),
                      key=lambda c: (c.get_actor_location() - W((0.0, 0.0), 3000.0)).length())
        capture.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        comp = capture.capture_component2d
        S['rt'] = unreal.RenderingLibrary.create_render_target2d(world, 1600, 900,
                                                                 unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
        comp.set_editor_property('texture_target', S['rt'])
        comp.set_editor_property('capture_source', unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
        comp.set_editor_property('capture_every_frame', False)
        comp.set_editor_property('fov_angle', 70.0)
        S['capture'] = capture
        # Paths across each lane before any breach: tank (own controller, known side) and infantry (no querier).
        paths = {}
        for key, (out, inn) in LANES.items():
            a, b = W(out, S['z'][key] + 50.0), W(inn, ground(world, inn) + 50.0)
            tank = tanks.get(key)
            ctl = tank.get_controller() if tank is not None else None
            paths[key] = {AGENT[key]: path(world, a, b, ctl if ctl is not None else S['nav'].get(AGENT[key]), AGENT[key]),
                          'Character': path(world, a, b, S['nav'].get('Character'), 'Character')}
        S['result']['paths_before'] = paths
        log('paths before %s' % json.dumps(paths))
        for key in LANES:
            eye, look = lane_eye(key)
            shoot('%s_before' % key, eye, look)
        for key, tank in tanks.items():
            inn = LANES[key][1]
            goal = W(inn, ground(world, inn) + 50.0)
            log('%s move -> %s' % (key, tank.move_to_location(goal, True, unreal.Rotator(0, 0, 0), False)))
            S['pics'] += [(S['t'] + dt, key, '%s_t%d' % (key, dt)) for dt in (4, 7, 12)]
        S['pics'].sort()
        S['phase'], S['mark'] = 'drive', S['t']
    elif phase == 'drive':
        world = ues().get_game_world()
        for key, tank in S['tanks'].items():
            if not alive(tank):
                continue
            out, inn = LANES[key]
            a, b = W(out), W(inn)
            loc = tank.get_actor_location()
            flat = unreal.Vector(loc.x, loc.y, 0.0)
            line = b - a
            lateral = (flat - a).cross(line).length() / max(line.length(), 1.0)
            progress = (flat - a).dot(line) / max(line.length() ** 2, 1.0)
            S[key + '_lat'] = max(S.get(key + '_lat', 0.0), lateral)
            if progress > 0.75 and key + '_crossed' not in S:
                S[key + '_crossed'] = round(S['t'] - S['mark'], 1)
                log('%s crossed after %.1f s, max lateral %.0f cm' % (key, S[key + '_crossed'], S[key + '_lat']))
        while S['pics'] and S['t'] >= S['pics'][0][0]:
            _, key, name = S['pics'].pop(0)
            eye, look = lane_eye(key)
            shoot(name, eye, look)
        if S['t'] - S['mark'] < 35.0:
            return
        ws = walls(world)
        lanes = {}
        for key, (out, inn) in LANES.items():
            # The wall piece nearest the lane's wall crossing.
            wall_point = W((3600.0, out[1])) if key != 'tiger' else W((out[0], -4000.0))
            piece = min(ws, key=lambda w: (unreal.Vector(w.get_actor_location().x, w.get_actor_location().y, 0)
                                            - wall_point).length())
            holes = piece.get_component_by_class(unreal.WallHoleDamageComponent)
            mesh = [c for c in piece.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == 'StaticMesh']
            rubble = sum(c.get_instance_count() for c in piece.get_components_by_class(unreal.InstancedStaticMeshComponent))
            lanes[key] = dict(crossed_s=S.get(key + '_crossed'), max_lateral_cm=round(S.get(key + '_lat', 0.0)),
                              piece=piece.get_actor_label() or piece.get_name(),
                              breaches=holes.get_breach_count() if holes else None,
                              removed=round(holes.get_removed_face_share(), 3) if holes else None,
                              health=round(piece.get_editor_property('health')), rubble=rubble,
                              collision=str(mesh[0].get_collision_enabled()) if mesh else None)
            lanes[key]['passed'] = bool(lanes[key]['crossed_s'] is not None and lanes[key]['max_lateral_cm'] < 300
                                        and (lanes[key]['breaches'] or 0) > 0)
        S['result']['drives'] = lanes
        log('drives %s' % json.dumps(lanes))
        # Infantry across a stretch the tanks did not touch (north wall, rel y 2400) must still go round.
        a, b = W((4800.0, 2600.0)), W((2900.0, 2600.0))
        a.z, b.z = ground(world, (4800.0, 2600.0)) + 50.0, ground(world, (2900.0, 2600.0)) + 50.0
        S['result']['character_untouched'] = path(world, a, b, S['nav'].get('Character'), 'Character')
        log('character untouched stretch %s' % S['result']['character_untouched'])
        # Kill test: an east-wall piece (rel y 3400, x -2500).
        target = W((-2500.0, 3400.0))
        other = min(ws, key=lambda w: (unreal.Vector(w.get_actor_location().x, w.get_actor_location().y, 0)
                                       - target).length())
        S['kill'], S['kill_z'] = other, other.get_actor_location().z
        origin, _ = other.get_actor_bounds(True)
        S['kill_origin'] = origin
        S['kill_eye'] = origin + unreal.Vector(-1200, 1300, 800)
        unreal.GameplayStatics.apply_damage(other, 5000.0, None, None, unreal.DamageType)
        log('killed %s' % other.get_name())
        shoot('kill_t0', S['kill_eye'], origin)
        S['phase'], S['mark'] = 'kill_wait', S['t']
    elif phase == 'kill_wait' and S['t'] - S['mark'] > 6.0:
        other = S['kill']
        result = dict(gone=not alive(other))
        if alive(other):
            mesh = [c for c in other.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == 'StaticMesh'][0]
            holes = other.get_component_by_class(unreal.WallHoleDamageComponent)
            rubble = sum(c.get_instance_count() for c in other.get_components_by_class(unreal.InstancedStaticMeshComponent))
            result.update(dz=round(other.get_actor_location().z - S['kill_z'], 2), visible=bool(mesh.is_visible()),
                          collision=str(mesh.get_collision_enabled()), rubble=rubble,
                          removed=round(holes.get_removed_face_share(), 3) if holes else None)
            result['passed'] = bool(abs(result['dz']) < 1.0 and result['visible'] and 'NO_COLLISION' in result['collision']
                                    and rubble > 0 and (result['removed'] or 0) > 0.85)
        else:
            result['passed'] = False
        shoot('kill_t6', S['kill_eye'], S['kill_origin'])
        S['result']['kill'] = result
        log('kill %s' % json.dumps(result, default=str))
        before = S['result'].get('paths_before', {})
        tanks_through = all(before.get(k, {}).get(AGENT[k], {}).get('through') for k in LANES)
        infantry_round = all(not before.get(k, {}).get('Character', {}).get('through') for k in LANES) and \
            not S['result'].get('character_untouched', {}).get('through')
        drives = all(v.get('passed') for v in S['result'].get('drives', {}).values())
        S['result']['summary'] = dict(tank_paths_through=tanks_through, infantry_paths_round=infantry_round,
                                      drives=drives, crumble=result['passed'])
        log('SUMMARY %s' % json.dumps(S['result']['summary']))
        log('ALL PASSED %s' % all(S['result']['summary'].values()))
        finish()


unreal.register_slate_post_tick_callback(tick)
log('script loaded')

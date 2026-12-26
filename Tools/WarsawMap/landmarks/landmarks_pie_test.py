"""Throwaway-editor test of the Warsaw landmarks on RTS_ToCopySmall (never saved): run through landmarks_test.sh.

1. nav: inside every solid footprint no agent finds navmesh; every agent gets round it; infantry walks through the three arches of
   the colonnade and tanks do not; the square round the fallen column stays open;
2. shells: a Panzer IV fires at castle, theatre and Prudential for 25 s; then every hole section gets one test hit;
3. damage in steps: each stage drops its part, deadly damage leaves everything standing;
4. pictures from the game camera ("scalability 3") before and after: normal, tilted, lowest and widest zoom.
Results: Saved/Warsaw/landmarks/test/result*.json + PNGs."""
import json
import math
import os

import unreal

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/landmarks/test/'
HOME = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Landmarks/BP_WAR_'
PZ4 = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G'
KIT = json.load(open('D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawLandmarks/warsaw_landmarks_kit.json'))
AT = {'RoyalCastle': (-9000, 0), 'GrandTheatre': (-3500, 0), 'Prudential': (900, 0), 'CentralStation': (5600, 0),
      'SaxonColonnade': (9000, -2300), 'SaxonFountain': (9000, 200), 'SigismundColumn': (9000, 2600)}
SOLID = {'RoyalCastle': (1900, 1200), 'GrandTheatre': (1000, 2200), 'Prudential': (850, 1100), 'CentralStation': (1200, 3800)}
FIRE = {'RoyalCastle': (-9000, 4600, -90), 'GrandTheatre': (-6000, 1200, 0), 'Prudential': (900, 4400, -90)}
AGENTS = ('Character', 'LightTank', 'MediumTank', 'HeavyTank')
# picture: (landmark, yaw the camera looks at, pitch, arm, look offset); -90 = the campaign's own direction (west)
VIEWS = {}
for n_ in SOLID:
    VIEWS[n_ + '_game'] = (n_, -90, 70, 3000, (0, 0, 0))
    VIEWS[n_ + '_tilt'] = (n_, -90, 52, 3000, (0, 300, 0))
    VIEWS[n_ + '_wide'] = (n_, -90, 52, 5200, (0, 0, 0))
    VIEWS[n_ + '_south'] = (n_, 0, 52, 4200, (0, 0, 0))
VIEWS['RoyalCastle_low'] = ('RoyalCastle', -90, 52, 1500, (-600, 1500, 0))
VIEWS['GrandTheatre_low'] = ('GrandTheatre', 0, 52, 1500, (-1300, 0, 0))
VIEWS['Prudential_low'] = ('Prudential', 0, 52, 1500, (-1200, 0, 0))
VIEWS['Prudential_square'] = ('Prudential', -90, 70, 3000, (-1900, 300, 0))
VIEWS['CentralStation_letters'] = ('CentralStation', -90, 52, 3000, (0, 3300, 0))
VIEWS['CentralStation_low'] = ('CentralStation', 0, 52, 1500, (-1500, -300, 0))
for n_ in ('SaxonColonnade', 'SaxonFountain', 'SigismundColumn'):
    VIEWS[n_ + '_game'] = (n_, -90, 52, 3000, (0, 0, 0))
    VIEWS[n_ + '_low'] = (n_, -60, 52, 1500, (0, 0, 0))
FEW = '-lmkfew' in unreal.SystemLibrary.get_command_line().lower()          # pictures after the damage only, and only these
if FEW:
    VIEWS = {k: v for k, v in VIEWS.items() if k in ('RoyalCastle_tilt', 'GrandTheatre_south', 'Prudential_tilt', 'CentralStation_tilt', 'RoyalCastle_low')}
NO_PICS = '-lmknopics' in unreal.SystemLibrary.get_command_line().lower()
S = {'phase': 'wait_load', 't': 0.0, 'mark': 0.0, 'log': [], 'pics': [], 'lm': {}, 'tanks': {}, 'busy': False}
os.makedirs(ROOT, exist_ok=True)
V = unreal.Vector


def log(m):
    S['log'].append('%.1f %s' % (S['t'], m))
    unreal.log('WLMT ' + m)


def go(phase):
    S['phase'], S['mark'] = phase, S['t']


def finish():
    json.dump(S['log'], open(ROOT + ('result_logic.json' if NO_PICS else 'result.json'), 'w'), indent=1)
    S['phase'] = 'done'
    unreal.SystemLibrary.quit_editor()


ues = lambda: unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def ground_z(world, x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, V(x, y, 20000), V(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                 False, [], unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit and hit.to_tuple()[0] else 0.0


def put(world, path, x, y, yaw=0.0, up=0.0):
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    return sub.spawn_actor_from_object(unreal.load_asset(path), V(x, y, ground_z(world, x, y) + up), unreal.Rotator(0, 0, yaw))


def place():
    world = ues().get_editor_world()
    log('map ' + world.get_path_name())
    for n, (x, y) in AT.items():
        zs = [ground_z(world, x + a, y + b) for a in (-900, 0, 900) for b in (-1100, 0, 1100)]
        put(world, HOME + n, x, y).set_actor_label('LMK_' + n)
        log('placed %s, ground %.0f..%.0f' % (n, min(zs), max(zs)))
    for n, (x, y, yaw) in FIRE.items():
        r = put(world, PZ4, x, y, yaw, 60).get_component_by_class(unreal.RTSComponent)
        r.set_editor_property('owning_player', 1)
    if not NO_PICS:
        cam = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(unreal.CameraActor, V(0, 6000, 3000), unreal.Rotator(0, 0, 0))
        cam.set_actor_label('LMK_Cam')


def find(world):
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.DestructableEnvActor):
        n = a.get_class().get_name()
        if n.startswith('BP_WAR_') and n[7:-2] in AT:
            S['lm'][n[7:-2]] = a
    tanks = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.TankMaster)
    for k, (x, y, _) in FIRE.items():
        near = [t for t in tanks if math.hypot(t.get_actor_location().x - x, t.get_actor_location().y - y) < 700]
        if near:
            S['tanks'][k] = near[0]
            near[0].set_editor_property('can_be_damaged', False)
    cams = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.CameraActor)
    S['camera'] = min(cams, key=lambda c: (c.get_actor_location() - V(0, 6000, 3000)).length()) if cams else None
    log('landmarks %s tanks %s' % (sorted(S['lm']), sorted(S['tanks'])))
    for k, a in S['lm'].items():
        inst = sum(c.get_instance_count() for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent))
        log('%s health %.0f meshes %d holes %d nav %d aims %d plants %d ticking %s' % (
            k, a.get_editor_property('Health'), len(a.get_components_by_class(unreal.StaticMeshComponent)), len(holes(a)),
            len(a.get_components_by_class(unreal.BoxComponent)), len(a.get_editor_property('AimOffsetPoints')), inst, a.is_actor_tick_enabled()))


holes = lambda a: a.get_components_by_class(unreal.WallHoleDamageComponent)


def nav_data(world, name):
    for n in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.RecastNavMesh):
        if name in n.get_name():
            return n


def on_nav(world, data, x, y, z):
    fn = getattr(unreal.NavigationSystemV1, 'k2_project_point_to_navigation', None) or unreal.NavigationSystemV1.project_point_to_navigation
    r = fn(world, V(x, y, z + 20), data, None, V(15, 15, 90))
    return bool(r[0]) if isinstance(r, tuple) else r is True or (r is not None and r is not False)


def path(world, data, a, b):
    p = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, a, b, data)
    pts = list(p.get_editor_property('path_points')) if p else []
    if not pts:
        return 'NO PATH', 0.0
    ln = sum((pts[i + 1] - pts[i]).length() for i in range(len(pts) - 1))
    return 'path %.0f (straight %.0f)%s' % (ln, (b - a).length(), ' PARTIAL' if p.is_partial() else ''), ln


def nav_checks(world):
    for ag in AGENTS:
        data = nav_data(world, ag)
        if not data:
            log('nav %s: no data' % ag)
            continue
        for n, (hx, hy) in SOLID.items():
            x, y = AT[n]
            z = S['gz'][n]
            pts = [(x + i, y + j) for i in range(-hx + 50, hx, 100) for j in range(-hy + 50, hy, 100)]
            on = sum(on_nav(world, data, i, j, z) for i, j in pts)
            r, _ = path(world, data, V(x - hx - 700, y, z), V(x + hx + 700, y, z))
            log('nav %s %s: %d of %d inside points on navmesh; round it %s' % (ag, n, on, len(pts), r))
        x, y = AT['SaxonColonnade']
        z = S['gz']['SaxonColonnade']
        for dx in (395, 0, -395):
            r, ln = path(world, data, V(x + dx, y - 700, z), V(x + dx, y + 700, z))
            log('nav %s colonnade arch %d: %s -> %s' % (ag, dx, r, 'THROUGH' if 0 < ln < 1500 else 'ROUND'))
            r, ln = path(world, data, V(x + dx, y - 330, z), V(x + dx, y + 330, z))     # the finder may take a neighbour arch on the long way
            log('nav %s colonnade arch %d, short: %s -> %s' % (ag, dx, r, 'THROUGH' if 0 < ln < 720 else 'CLOSED'))
        for n in ('SigismundColumn', 'SaxonFountain'):
            x, y = AT[n]
            r, _ = path(world, data, V(x, y - 1300, z), V(x, y + 1300, z))
            log('nav %s %s: centre free %s; across %s' % (ag, n, on_nav(world, data, x, y, S['gz'][n]), r))
    row = nav_data(world, 'Character')
    for n in ('SigismundColumn', 'SaxonColonnade'):
        for i in range(1000, -1001, -100):
            log('MAP %s %5d %s' % (n, i, ''.join('.' if on_nav(world, row, AT[n][0] + i, AT[n][1] + j, S['gz'][n]) else '#' for j in range(-900, 901, 75))))


def mesh_named(a, name):
    return [m for m in a.get_components_by_class(unreal.StaticMeshComponent) if m.get_name() == name][0]


def test_hits():
    good = tot = 0
    for k, a in S['lm'].items():
        for h in holes(a):
            n = str(h.get_editor_property('WallMeshComponentName'))
            mesh = mesh_named(a, n)
            o, e, _ = unreal.SystemLibrary.get_component_bounds(mesh)
            before, removed, tries = h.get_hole_count(), 0.0, 0
            for zz in (250, 450, 700, 120):
                for ang in (0, 180, 90, 270, 45, 225, 135, 315):
                    for off in (0, 170, -260, 420):
                        if removed > 0:
                            break
                        tries += 1
                        d = V(math.cos(math.radians(ang)), math.sin(math.radians(ang)), -0.05)
                        start = V(o.x - d.y * off, o.y + d.x * off, S['gz'][k] + zz) - d * 5000
                        hit = mesh.line_trace_component(start, start + d * 10000, False, False, False)
                        if hit:
                            removed = h.debug_fire_test_hit(hit[0], d, 88.0)
            mats = [mesh.get_material(i).get_name() for i in range(mesh.get_num_materials())]
            tot += 1
            good += removed > 0
            log('hit %s %s: holes %d -> %d, removed %.2f m2 after %d tries, slots %s %s' % (k, n, before, h.get_hole_count(), removed, tries, mats, '' if removed > 0 else 'NONE'))
    log('HITS %d of %d sections open a hole' % (good, tot))


def drops(a):
    return {str(c.get_editor_property('component_tags')[0]): c for c in a.get_components_by_class(unreal.StaticMeshComponent) if c.get_editor_property('component_tags')}


def damage(share):
    """Takes every tower down to this share of its health."""
    for k, a in S['lm'].items():
        if isinstance(a, unreal.BellTower):
            unreal.GameplayStatics.apply_damage(a, max(1.0, a.get_editor_property('Health') - share * a.get_max_health()), None, None, unreal.DamageType)


def report_drops(when):
    for k, a in S['lm'].items():
        if isinstance(a, unreal.BellTower):
            t = []
            for tag, c in sorted(S['parts'][k].items()):
                p = unreal.SystemLibrary.get_component_bounds(c)[0]
                t.append('%s z %.0f->%.0f drift %.0f%s' % (tag, S['rest'][k][tag].z - S['gz'][k], p.z - S['gz'][k], math.hypot(p.x - S['rest'][k][tag].x, p.y - S['rest'][k][tag].y),
                                                           '' if c.is_visible() else ' hidden'))
            log('%s %s: health %.0f stages %d %s' % (when, k, a.get_editor_property('Health'), a.get_damage_stages_reached(), t))


def queue(prefix, names):
    if NO_PICS:
        return
    for n in names:
        lm, yaw, pitch, arm, off = VIEWS[n]
        look = V(AT[lm][0] + off[0], AT[lm][1] + off[1], S['gz'][lm] + 23)
        y, p = math.radians(yaw), math.radians(pitch)
        S['pics'].append((prefix + n, look - V(math.cos(y) * math.cos(p), math.sin(y) * math.cos(p), -math.sin(p)) * arm, look))


def pictures(nxt):
    if S['t'] - S['mark'] < (1.5 if S.get('pending') else 2.5):
        return
    if S.get('pending'):
        name = S.pop('pending')
        S['mark'] = S['t']
        unreal.SystemLibrary.execute_console_command(ues().get_game_world(), 'ShowFlag.PostProcessMaterial 0')
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, ROOT + name + '.png', camera=S['camera'])
        return
    if S['pics']:
        name, eye, look = S['pics'].pop(0)
        c = S['camera']
        c.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        c.set_actor_location(eye, False, True)
        c.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(eye, look), True)
        unreal.GameplayStatics.get_player_controller(ues().get_game_world(), 0).set_view_target_with_blend(c, 0.0)
        S['pending'], S['mark'] = name, S['t']
        return
    go(nxt)


def building(world):
    try:
        return bool(unreal.NavigationSystemV1.is_navigation_being_built(world))
    except Exception:  # noqa: BLE001
        return False


def tick(delta):
    S['t'] += min(delta, 0.5)
    if S['busy'] or S['phase'] == 'done':
        return
    S['busy'] = True
    try:
        step()
    finally:
        S['busy'] = False


def step():
    p, el = S['phase'], S['t'] - S['mark']
    try:
        world = ues().get_game_world()
        if p == 'wait_load' and S['t'] > 15:
            place()
            unreal.SystemLibrary.execute_console_command(ues().get_editor_world(), 'RebuildNavigation')
            go('editor_nav')
        elif p == 'editor_nav' and el > 4 and (not building(ues().get_editor_world()) or el > 150):
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            go('wait_pie')
        elif p == 'wait_pie':
            if world is not None and el > 12:
                unreal.SystemLibrary.execute_console_command(world, 'scalability 3')
                unreal.GameplayStatics.set_game_paused(world, False)
                S['gz'] = {k: ground_z(world, AT[k][0] + SOLID.get(k, (700, 0))[0] + 400, AT[k][1]) for k in AT}
                find(world)
                S['parts'] = {k: drops(a) for k, a in S['lm'].items()}
                S['rest'] = {k: {t: unreal.SystemLibrary.get_component_bounds(c)[0] for t, c in d.items()} for k, d in S['parts'].items()}
                go('nav')
            elif el > 200:
                log('ERROR PIE never started')
                finish()
        elif p == 'nav' and el > 3 and (not building(world) or el > 60):
            log('PIE nav idle after %.0f s, ground %s' % (el, S['gz']))
            nav_checks(world)
            queue('a_', [] if FEW else list(VIEWS))
            go('pics_new')
        elif p == 'pics_new':
            pictures('fire')
        elif p == 'fire':
            for k, t in S['tanks'].items():
                log('attack %s -> %s' % (k, t.attack_actor(S['lm'][k], True)))
            go('firing')
        elif p == 'firing' and el > 25:
            for k, a in S['lm'].items():
                log('real fire %s: health %.0f, holes %s' % (k, a.get_editor_property('Health'), {str(h.get_editor_property('WallMeshComponentName')): h.get_hole_count() for h in holes(a) if h.get_hole_count()}))
            for t in S['tanks'].values():
                if unreal.SystemLibrary.is_valid(t) and hasattr(t, 'stop_command'):
                    t.stop_command()
            damage(0.9)
            go('stage1')
        elif p == 'stage1' and el > 9:
            report_drops('stage1')
            test_hits()
            damage(0.7)
            go('stage2')
        elif p == 'stage2' and el > 9:
            report_drops('stage2')
            damage(0.5)
            go('stage3')
        elif p == 'stage3' and el > 9:
            report_drops('stage3')
            queue('b_', [n for n in VIEWS if n.endswith(('_tilt', '_south', '_low'))])
            go('pics_hit')
        elif p == 'pics_hit':
            pictures('kill')
        elif p == 'kill':
            for k, a in S['lm'].items():
                unreal.GameplayStatics.apply_damage(a, 1.0e7 if isinstance(a, unreal.BellTower) else 9.0e4, None, None, unreal.DamageType)
            go('after')
        elif p == 'after' and el > 8:
            for k, a in S['lm'].items():
                ok = unreal.SystemLibrary.is_valid(a)
                vis = sum(m.is_visible() for m in a.get_components_by_class(unreal.StaticMeshComponent)) if ok else 0
                log('after heavy damage %s: valid %s, visible meshes %d, health %.0f' % (k, ok, vis, a.get_editor_property('Health') if ok else -1))
            finish()
    except Exception as error:  # noqa: BLE001
        log('ERROR %s: %r' % (p, error))
        finish()
    if S['t'] > 900 and S['phase'] != 'done':
        log('ERROR timeout in ' + S['phase'])
        finish()


unreal.register_slate_post_tick_callback(tick)
log('loaded')

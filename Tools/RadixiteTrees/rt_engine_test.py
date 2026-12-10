"""Throwaway-editor test + pictures of the eight Radixite trees. Never in the shared editor; RTS_ToCopySmall is never
saved; the editor quits at the end. Launch: powershell -File run_engine_test.ps1 (takes the Radixite trees lock).
Derived from Source/Tools/OreMineralFlora/trees/flora_tree_test.py.

1. Lineup row at y = +LINE_Y: a harvestable Radixite crystal (the glow the trees must stay under), a parked Pz IV G for
   scale, then the eight trees. Pictures from the game camera (65 deg down, 5000 cm arm, 60 deg FOV) and close-ups.
2. Crush lanes along world Y (tree at y 0, vehicle starts START_Y before and is ordered START_Y past it): medium trees
   (MediumOrHeavyTank) vs Luchs (detour) and Pz IV (crush), shrubs (AnyTank) vs Luchs (crush). Paths across every lane
   per agent (Character, LightTank, MediumTank, HeavyTank) before and after.
Results: Saved/RadixiteTrees/test/<run>/result.json + PNGs.
"""
import json
import math
import os

import unreal

RUN = os.environ.get('RT_RUN', 'run1')
ROOT = 'D:/UE5Projects/RTS_Survival/Saved/RadixiteTrees/test/%s/' % RUN
OUT = ROOT + 'result.json'
HOME = '/Game/RTS_Survival/Blueprints/Environment/RadixiteTrees/'
CRYSTAL = '/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/Resource_Radixite_Crystal_NoDecal'
V = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/'
VEHICLES = {
    'Luchs': V + 'Ger_Light/PanzerII_Luchs/Ger_Vehicle_PanzerII_Luchs.Ger_Vehicle_PanzerII_Luchs_C',
    'PzIV_G': V + 'Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C',
}
LANE_DX = 2300.0
_LANES = [
    ('L1', 'Giftlaub_Flaschenbaum', 'PzIV_G', 'crush'),
    ('L2', 'Giftlaub_Flaschenbaum', 'Luchs', 'detour'),
    ('L3', 'Giftlaub_Zwillingsbeule', 'PzIV_G', 'crush'),
    ('L4', 'Schwarzglut_Glutspitze', 'PzIV_G', 'crush'),
    ('L5', 'Schwarzglut_Buckeldorn', 'Luchs', 'detour'),
    ('L6', 'Giftlaub_Beulenstrauch', 'Luchs', 'crush'),
    ('L7', 'Schwarzglut_Glutdornbusch', 'Luchs', 'crush'),
    ('L8', 'Schwarzglut_Dornkrone', 'PzIV_G', 'crush'),
]
LANES = {k: ((i - 3.5) * LANE_DX, tree, veh, exp) for i, (k, tree, veh, exp) in enumerate(_LANES)}
ORDER = ['Giftlaub_Flaschenbaum', 'Giftlaub_Haengegift', 'Giftlaub_Zwillingsbeule', 'Giftlaub_Beulenstrauch',
         'Schwarzglut_Dornkrone', 'Schwarzglut_Glutspitze', 'Schwarzglut_Buckeldorn', 'Schwarzglut_Glutdornbusch']
NAMES = ['Crystal', 'PzIV_parked'] + ORDER
SHOT_TARGETS = ['Giftlaub_Haengegift', 'Schwarzglut_Buckeldorn']     # real Pz IV fire until they die
DEBUG_TARGETS = ['Giftlaub_Flaschenbaum', 'Schwarzglut_Dornkrone']   # Debug_FireTestHit holes, no damage
SHOOTER_DY = 3200.0
LINE_Y = 5200.0
LINE_X0 = -5400.0
LINE_DX = 1100.0
START_Y = 2400.0
MOVE_SECONDS = 100.0
FILTERS = {a: f'/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_{n}.RTS_NavFilter_{n}_C'
           for a, n in (('Character', 'Characters'), ('LightTank', 'LightTanks'), ('MediumTank', 'MediumTanks'), ('HeavyTank', 'HeavyTanks'))}
S = {'phase': 'wait_load', 't': 0.0, 'mark': 0.0, 'log': [], 'trees': {}, 'tanks': {}, 'line': {}, 'result': {}, 'track': {}}


def log(message):
    S['log'].append(f'{S["t"]:.1f} {message}')
    unreal.log('RT_TEST ' + message)


def finish():
    try:
        json.dump(dict(log=S['log'], result=S['result']), open(OUT, 'w'), indent=1, default=str)
    finally:
        unreal.SystemLibrary.quit_editor()
        S['phase'] = 'done'


def game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def alive(actor):
    try:
        return actor is not None and unreal.SystemLibrary.is_valid(actor)
    except Exception:  # noqa: BLE001
        return False


def nav_building(world):
    fn = getattr(unreal.NavigationSystemV1, 'is_navigation_being_built', None)
    try:
        return bool(fn(world)) if fn else False
    except Exception:  # noqa: BLE001
        return False


def ground_z(world, x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    t = hit.to_tuple() if hit else None
    return (t[4].z, True) if t and t[0] else (0.0, False)


def main_mesh(actor):
    comps = actor.get_components_by_class(unreal.StaticMeshComponent)
    for c in comps:
        if c.get_name() == 'Tree':
            return c
    for c in comps:     # fall back to the component that holds a Radixite tree mesh
        sm = c.get_editor_property('static_mesh')
        if sm is not None and sm.get_name().startswith('SM_RadTree_'):
            return c
    return None


def hp(actor):
    try:
        return round(float(actor.get_editor_property('Health')))
    except Exception:  # noqa: BLE001
        return None


def set_owner(actor, player):
    comp = actor.get_component_by_class(unreal.RTSComponent) if actor else None
    if comp is not None:
        comp.set_editor_property('owning_player', player)
    return comp is not None


def tree_class(key):
    name = 'BP_RadTree_' + key
    return unreal.load_class(None, f'{HOME}{name}.{name}_C')


def place_all():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    log(f'editor map {world.get_path_name()}')
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    misses = []
    for key, (x, tree, vehicle, _) in LANES.items():
        z, ok = ground_z(world, x, 0.0)
        misses += [] if ok else [key]
        a = eas.spawn_actor_from_class(tree_class(tree), unreal.Vector(x, 0.0, z), unreal.Rotator(0, 0, 0))
        a.set_actor_label(f'RT_{key}_{tree}')
        z, ok = ground_z(world, x, START_Y)
        tank = eas.spawn_actor_from_class(unreal.load_class(None, VEHICLES[vehicle]), unreal.Vector(x, START_Y, z + 50), unreal.Rotator(0, 0, -90))
        log(f'{key}: {tree} and {vehicle}, owner set {set_owner(tank, 1)}')
    cls = {'Crystal': unreal.load_class(None, CRYSTAL + '.' + CRYSTAL.split('/')[-1] + '_C'), 'PzIV_parked': unreal.load_class(None, VEHICLES['PzIV_G'])}
    for i, k in enumerate(NAMES):
        x = LINE_X0 + LINE_DX * i
        z, ok = ground_z(world, x, LINE_Y)
        misses += [] if ok else ['line_' + k]
        c = cls.get(k) or tree_class(k)
        a = eas.spawn_actor_from_class(c, unreal.Vector(x, LINE_Y, z + (50 if k == 'PzIV_parked' else 0)), unreal.Rotator(0, 0, 90 if k == 'PzIV_parked' else 0))
        if a is None:
            log(f'line spawn failed {k}')
            continue
        a.set_actor_label('RTLINE_' + k)
        if k == 'PzIV_parked':
            set_owner(a, 1)
    for k in SHOT_TARGETS:
        x = LINE_X0 + LINE_DX * NAMES.index(k)
        z, ok = ground_z(world, x, LINE_Y + SHOOTER_DY)
        a = eas.spawn_actor_from_class(cls['PzIV_parked'], unreal.Vector(x, LINE_Y + SHOOTER_DY, z + 50), unreal.Rotator(0, 0, -90))
        a.set_actor_label('RTSHOOT_' + k)
        set_owner(a, 1)
    eas.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0, 9000, 2000))
    log(f'ground trace misses {misses}')


def find_runtime(world):
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        name = actor.get_class().get_name()
        loc = actor.get_actor_location()
        if abs(loc.y - LINE_Y) < 300:
            for i, k in enumerate(NAMES):
                if abs(loc.x - (LINE_X0 + LINE_DX * i)) < 150 and ('BP_RadTree' in name or 'Vehicle' in name or 'Radixite' in name):
                    S['line'][k] = actor
            continue
        for key, (x, tree, _, _) in LANES.items():
            if name == f'BP_RadTree_{tree}_C' and abs(loc.x - x) < 200 and abs(loc.y) < 200:
                S['trees'][key] = actor
    for tank in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.TankMaster):
        loc = tank.get_actor_location()
        for key, (x, _, _, _) in LANES.items():
            if abs(loc.x - x) < 300 and abs(loc.y - START_Y) < 500:
                S['tanks'][key] = tank
    S['shooters'] = {}
    for tank in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.TankMaster):
        loc = tank.get_actor_location()
        for k in SHOT_TARGETS:
            if abs(loc.x - (LINE_X0 + LINE_DX * NAMES.index(k))) < 300 and abs(loc.y - (LINE_Y + SHOOTER_DY)) < 500:
                S['shooters'][k] = tank
    cams = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.CameraActor)
    S['camera'] = min(cams, key=lambda c: (c.get_actor_location() - unreal.Vector(0, 9000, 2000)).length())
    log(f'runtime trees {sorted(S["trees"])} tanks {sorted(S["tanks"])} line {sorted(S["line"])}')


def navmeshes(world):
    out = {}
    allnav = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.RecastNavMesh)
    for nav in allnav:
        for agent in ('LightTank', 'MediumTank', 'HeavyTank'):
            if agent in nav.get_name():
                out[agent] = nav
    rest = [n for n in allnav if n not in out.values()]
    if rest:
        out['Character'] = rest[0]
    log(f'navmeshes {dict((k, v.get_name()) for k, v in out.items())}')
    return out


def path(world, a, b, nav_data, filter_class):
    try:
        p = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, a, b, nav_data, filter_class)
        pts = list(p.get_editor_property('path_points')) if p else []
    except Exception as error:  # noqa: BLE001
        return dict(error=repr(error)[:100])
    if not pts:
        return dict(length=None)
    length = sum((pts[i + 1] - pts[i]).length() for i in range(len(pts) - 1))
    side = max(abs(pt.x - a.x) for pt in pts)
    return dict(length=round(length), partial=bool(p.is_partial()), side_cm=round(side), through=bool(side < 30 and not p.is_partial()))


def across_paths(world, key):
    x = LANES[key][0]
    z = S['origins'][key].z
    a, b = unreal.Vector(x, 700, z + 20), unreal.Vector(x, -700, z + 20)
    return {agent: path(world, a, b, nav, unreal.load_class(None, FILTERS[agent])) for agent, nav in S['nav'].items()}


def tree_state(key):
    tree = S['trees'].get(key)
    if not alive(tree):
        return None
    mesh = main_mesh(tree) or tree.root_component
    rot = mesh.get_world_rotation()
    return dict(z=round(mesh.get_world_location().z - S['origins'][key].z, 1), pitch=round(rot.pitch, 1), roll=round(rot.roll, 1),
                visible=bool(mesh.is_visible()), collision=str(mesh.get_collision_enabled()).split('.')[-1].split(':')[0],
                life=round(tree.get_life_span(), 1), health=hp(tree))


def setup_report(key):
    tree = S['trees'][key]
    mesh = main_mesh(tree)
    if mesh is None:
        return dict(cls=tree.get_class().get_name(), error='no tree mesh component',
                    components=[(c.get_name(), c.get_class().get_name()) for c in tree.get_components_by_class(unreal.ActorComponent)])
    navs = []
    for n in tree.get_components_by_class(unreal.NavModifierComponent):
        ac = n.get_editor_property('area_class')
        navs.append(ac.get_name() if ac else None)
    crush = None
    try:
        crush = str(tree.get_editor_property('TankDestructionType'))
    except Exception:  # noqa: BLE001
        pass
    sm = mesh.get_editor_property('static_mesh')
    return dict(cls=tree.get_class().get_name(), mesh=sm.get_name() if sm else None,
                materials=[mesh.get_material(i).get_name() for i in range(mesh.get_num_materials())], scale=str(tree.get_actor_scale3d()),
                nav=navs, crush=crush, health=hp(tree))


def sample():
    for key in LANES:
        tank = S['tanks'].get(key)
        x = LANES[key][0]
        track = S['track'].setdefault(key, dict(max_side_near=0.0, cross_side=None, crush=None, gone_at=None, last=None))
        if alive(tank):
            loc = tank.get_actor_location()
            track['last'] = (round(loc.x - x), round(loc.y))
            if abs(loc.y) < 450:
                track['max_side_near'] = max(track['max_side_near'], abs(loc.x - x))
            if track['cross_side'] is None and loc.y < 0:
                track['cross_side'] = round(loc.x - x)
        state = tree_state(key)
        if state is None:
            if track['gone_at'] is None:
                track['gone_at'] = round(S['t'] - S['order_time'], 1)
            if track['crush'] is None:
                track['crush'] = dict(time=track['gone_at'], vehicle_at=track['last'], first='gone')
            continue
        start = S['initial'][key]
        changed = abs(state['z']) > 1 or abs(state['pitch'] - start['pitch']) > 1 or abs(state['roll'] - start['roll']) > 1 or \
            state['life'] > 0 or not state['visible'] or state['collision'] != start['collision']
        if changed and track['crush'] is None:
            track['crush'] = dict(time=round(S['t'] - S['order_time'], 1), vehicle_at=track['last'], first=state)
            log(f'{key}: tree changed {json.dumps(track["crush"])}')


def holes_of(actor):
    return actor.get_component_by_class(unreal.WallHoleDamageComponent) if alive(actor) else None


def hole_state(actor):
    if not alive(actor):
        return 'gone'
    mesh, hc = main_mesh(actor), holes_of(actor)
    rot = mesh.get_world_rotation()
    return dict(health=hp(actor), holes=hc.get_hole_count() if hc else None, slot0=mesh.get_material(0).get_name(), pitch=round(rot.pitch, 1),
                roll=round(rot.roll, 1), z=round(mesh.get_world_location().z - actor.get_actor_location().z, 1), visible=bool(mesh.is_visible()),
                life=round(actor.get_life_span(), 1))


def debug_hits(k):
    tree = S['line'][k]
    mesh, hc = main_mesh(tree), holes_of(tree)
    before = (hc.get_hole_count(), mesh.get_material(0).get_name())
    o = tree.get_actor_location()
    out = []
    for i, (calibre, h) in enumerate(((75.0, 110.0), (37.0, 180.0), (88.0, 250.0))):
        target = o + unreal.Vector(-15 + 15 * i, 0, h)
        start = target + unreal.Vector(80 * (i - 1), 1500, 150)
        direction = (target - start).normal()
        hit = mesh.line_trace_component(start, start + direction * 4000, False, False, False)
        if not hit:
            out.append('missed')
            continue
        out.append(round(hc.debug_fire_test_hit(hit[0], direction, calibre), 3))
    return dict(before=before, after=(hc.get_hole_count(), mesh.get_material(0).get_name()), removed_m2=out, health=hp(tree))


def material_stats():
    mel = unreal.MaterialEditingLibrary
    out = {}
    for n in ('M_RadTree_Trunk', 'M_RadTree_Trunk_WallHoles', 'M_RadTree_Foliage'):
        m = unreal.load_asset(HOME + 'Materials/' + n)
        st = mel.get_statistics(m)
        out[n] = dict(ps=st.num_pixel_shader_instructions, vs=st.num_vertex_shader_instructions, blend=str(m.get_editor_property('blend_mode')))
    return out


# ---------------------------------------------------------------- pictures
def aim(eye, look):
    camera = S['camera']
    camera.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    camera.set_actor_location(eye, False, True)
    camera.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(eye, look), True)
    camera.camera_component.set_editor_property('field_of_view', S.get('fov', 60.0))
    unreal.GameplayStatics.get_player_controller(game_world(), 0).set_view_target_with_blend(camera, 0.0)


def shoot(name, w=1920, h=1080):
    S['busy'] = True
    try:
        unreal.AutomationLibrary.take_high_res_screenshot(w, h, f'{ROOT}{name}.png', camera=S['camera'])
    finally:
        S['busy'] = False
    log(f'picture {name}')


def rts_eye(target, dist, pitch=65.0):
    a = math.radians(pitch)
    return target + unreal.Vector(0.0, math.cos(a) * dist, math.sin(a) * dist)


def line_pos(k):
    return unreal.Vector(LINE_X0 + LINE_DX * NAMES.index(k), LINE_Y, S['line_z'])


def build_shots():
    """(name, eye, look, w, h, fov)."""
    shots = []
    a = (line_pos(NAMES[0]) + line_pos(NAMES[5])) * 0.5 + unreal.Vector(0, 0, 250)
    b = (line_pos(NAMES[4]) + line_pos(NAMES[9])) * 0.5 + unreal.Vector(0, 0, 250)
    mid = (line_pos(NAMES[0]) + line_pos(NAMES[9])) * 0.5 + unreal.Vector(0, 0, 250)
    shots.append(('game_cam_a', rts_eye(a, 5000.0), a, 1920, 1080, 60.0))      # the default game frame (5000 cm arm)
    shots.append(('game_cam_b', rts_eye(b, 5000.0), b, 1920, 1080, 60.0))
    shots.append(('game_cam_far', rts_eye(mid, 8500.0), mid, 1920, 1080, 60.0))
    shots.append(('lineup_low', mid + unreal.Vector(0, 5200, 500), mid + unreal.Vector(0, 0, 250), 1920, 900, 60.0))
    for k in ORDER:
        tall = k.endswith('Glutspitze')
        small = k.endswith(('strauch', 'busch'))
        p = line_pos(k) + unreal.Vector(0, 0, 150 if small else (550 if tall else 350))
        shots.append(('close_' + k, rts_eye(p, 1300.0 if small else (2400.0 if tall else 1800.0), pitch=40.0), p, 1600, 900, 50.0))
    return shots


# ---------------------------------------------------------------- phases
def tick(delta):
    S['t'] += delta
    if S['phase'] == 'done' or S.get('busy') or S.get('in_tick'):
        return      # in_tick: spawning / dialogs pump Slate and re-enter this callback in the same frame (run 1 placed 12x)
    S['in_tick'] = True
    try:
        _tick()
    finally:
        S['in_tick'] = False


def clear_aircraft():
    # RTS_ToCopySmall spawns two Rus_PE2_Aircraft_3x250 that strafe and bomb the L1 corner (run5: the L1 Pz IV died
    # before its order). The test owns no aircraft, so any in the game world goes.
    world = game_world()
    if world is None or S['t'] - S.get('air_check', -9.0) < 1.0:
        return
    S['air_check'] = S['t']
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Pawn):
        if 'Aircraft' in a.get_class().get_name():
            S.setdefault('aircraft_removed', []).append(a.get_class().get_name())
            log(f'removed aircraft {a.get_name()} at {S["t"]:.1f} s')
            a.destroy_actor()


def _tick():
    phase = S['phase']
    try:
        if phase not in ('wait_load', 'editor_nav', 'wait_pie'):
            clear_aircraft()
        if phase == 'wait_load' and S['t'] > 15.0:
            place_all()
            editor_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            unreal.SystemLibrary.execute_console_command(editor_world, 'RebuildNavigation')
            S['phase'], S['mark'] = 'editor_nav', S['t']
        elif phase == 'editor_nav' and S['t'] - S['mark'] > 3.0:
            editor_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            if nav_building(editor_world) and S['t'] - S['mark'] < 120.0:
                return
            log(f'editor navmesh rebuilt in {S["t"] - S["mark"]:.1f} s')
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'wait_pie', S['t']
        elif phase == 'wait_pie':
            world = game_world()
            if world is not None and S['t'] - S['mark'] > 12.0:
                unreal.GameplayStatics.set_game_paused(world, False)
                for cmd in ('r.TextureStreaming 0', 'r.ForceLOD -1'):
                    unreal.SystemLibrary.execute_console_command(world, cmd)
                find_runtime(world)
                S['origins'] = {k: t.get_actor_location() for k, t in S['trees'].items()}
                S['line_z'] = ground_z(world, LINE_X0, LINE_Y)[0]
                S['phase'], S['mark'] = 'registered', S['t']
            elif S['t'] - S['mark'] > 150.0:
                log('pie never started')
                finish()
        elif phase == 'registered':
            world = game_world()
            if (nav_building(world) and S['t'] - S['mark'] < 40.0) or S['t'] - S['mark'] < 4.0:
                return
            S['nav'] = navmeshes(world)
            S['initial'] = {k: tree_state(k) for k in S['trees']}
            S['result']['setup'] = {k: setup_report(k) for k in S['trees']}
            S['result']['paths_before'] = {k: across_paths(world, k) for k in S['trees']}
            for key in S['trees']:
                log(f'{key} setup {json.dumps(S["result"]["setup"][key])}')
                log(f'{key} paths before {json.dumps(S["result"]["paths_before"][key])}')
            S['shots'] = build_shots()
            S['phase'], S['mark'] = 'pics', S['t']
            S['aimed'] = None
        elif phase == 'pics':
            if S.get('shot_at') is not None and S['t'] - S['shot_at'] < 2.0:
                return
            S['shot_at'] = None
            if not S['shots']:
                S['result']['material_stats'] = material_stats()
                log(f'material stats {json.dumps(S["result"]["material_stats"])}')
                S['holeshots'] = [(k, 'before') for k in DEBUG_TARGETS] + [('hits', None)] + [(k, 'after') for k in DEBUG_TARGETS]
                S['phase'], S['mark'], S['aimed'] = 'holes', S['t'], None
                return
            name, eye, look, w, h, fov = S['shots'][0]
            if S['aimed'] != name:
                S['fov'] = fov
                aim(eye, look)
                S['aimed'], S['mark'] = name, S['t']
            elif S['t'] - S['mark'] > 2.0:
                shoot(name, w, h)
                S['shots'].pop(0)
                S['shot_at'] = S['t']
        elif phase == 'holes':
            if S.get('shot_at') is not None and S['t'] - S['shot_at'] < 2.0:
                return
            S['shot_at'] = None
            if not S['holeshots'] and not S.get('lanes_done'):
                # lanes first: the shooters' overshoot killed lane tanks before their orders (run3 L6, run4 L1)
                mid = unreal.Vector(0, 0, S['origins']['L4'].z + 200)
                S['fov'] = 60.0
                aim(mid + unreal.Vector(0, 9000, 13000), mid)
                S['phase'], S['mark'] = 'lanes_pic', S['t']
                return
            if not S['holeshots']:
                S['result']['shells'] = {}
                for k in SHOT_TARGETS:
                    tank = S['shooters'].get(k)
                    try:
                        r = str(tank.attack_actor(S['line'][k], True))
                    except Exception as error:  # noqa: BLE001
                        r = repr(error)[:120]
                    S['result']['shells'][k] = dict(order=r, history=[], died_at=None)
                    log(f'{k}: Pz IV AttackActor -> {r}')
                S['fov'] = 45.0
                p = (line_pos(SHOT_TARGETS[0]) + line_pos(SHOT_TARGETS[1])) * 0.5 + unreal.Vector(0, 0, 250)
                aim(p + unreal.Vector(0, 2200, 1500), p)
                S['phase'], S['mark'] = 'shelling', S['t']
                return
            k, tag = S['holeshots'][0]
            if k == 'hits':
                S['result']['debug_hits'] = {t: debug_hits(t) for t in DEBUG_TARGETS}
                log(f'debug hits {json.dumps(S["result"]["debug_hits"])}')
                S['holeshots'].pop(0)
                return
            if S['aimed'] != (k, tag):
                S['fov'] = 40.0
                p = line_pos(k) + unreal.Vector(0, 0, 180)
                aim(p + unreal.Vector(0, 750, 260), p)
                S['aimed'], S['mark'] = (k, tag), S['t']
            elif S['t'] - S['mark'] > 2.0:
                shoot(f'holes_{tag}_{k}', 1600, 900)
                S['holeshots'].pop(0)
                S['shot_at'] = S['t']
        elif phase == 'shelling':
            el = S['t'] - S['mark']
            for k in SHOT_TARGETS:
                r = S['result']['shells'][k]
                st = hole_state(S['line'].get(k))
                if not r['history'] or r['history'][-1][1] != st and len(r['history']) < 60:
                    r['history'].append((round(el, 1), st))
                if r['died_at'] is None and (st == 'gone' or (isinstance(st, dict) and (st['health'] or 0) <= 0)):
                    r['died_at'] = round(el, 1)
                    log(f'{k}: died at {r["died_at"]} s {json.dumps(st)}')
                    S.setdefault('death_pics', []).append((k, S['t'] + 1.2))
            dp = S.get('death_pics', [])
            if dp and S['t'] >= dp[0][1]:
                k = dp.pop(0)[0]
                p = line_pos(k) + unreal.Vector(0, 0, 200)
                S['fov'] = 45.0
                aim(p + unreal.Vector(900, 1300, 700), p)
                shoot('death_' + k, 1600, 900)
                return
            done = all(S['result']['shells'][k]['died_at'] is not None for k in SHOT_TARGETS)
            if (done and not dp and el > 8.0 and all(S['t'] - S['result']['shells'][k]['died_at'] - S['mark'] > 6.0 for k in SHOT_TARGETS)) or el > 60.0:
                for k in SHOT_TARGETS:
                    r = S['result']['shells'][k]
                    r['holed_before_death'] = any(isinstance(h[1], dict) and (h[1]['holes'] or 0) > 0 for h in r['history'])
                    log(f'{k} shells {json.dumps(r)}')
                S['phase'], S['mark'] = 'end_wait', S['t']
        elif phase == 'lanes_pic' and S['t'] - S['mark'] > 2.0:
            shoot('lanes_before')
            S['phase'], S['mark'] = 'orders', S['t']
        elif phase == 'orders' and S['t'] - S['mark'] > 2.0:
            # A tank whose command component is not initialised yet throws "ObjectInstance is null" (run3, L1 + L6):
            # retry the failed lanes every tick for up to 15 s before the move clock starts.
            if 'order_pending' not in S:
                S['order_pending'], S['order_time'] = list(LANES), S['t']
            sample()   # tanks given their order already drive while a lagging lane is retried
            for key in list(S['order_pending']):
                x = LANES[key][0]
                target = unreal.Vector(x, -START_Y, S['origins'][key].z + 20)
                try:
                    result = S['tanks'][key].move_to_location(target, True, unreal.Rotator(0, 0, -90), False)
                    S['order_pending'].remove(key)
                    log(f'{key}: MoveToLocation -> {result} after {S["t"] - S["order_time"]:.1f} s')
                except Exception as error:  # noqa: BLE001
                    if S['t'] - S['order_time'] > 15.0:
                        S['order_pending'].remove(key)
                        log(f'{key}: MoveToLocation -> failed {error!r}'[:200])
            if not S['order_pending']:
                S['phase'], S['mark'] = 'moving', S['t']
        elif phase == 'moving':
            sample()
            elapsed = S['t'] - S['mark']
            arrived = len(S['track']) == len(LANES) and all(isinstance(t.get('last'), tuple) and t['last'][1] < -START_Y + 400 for t in S['track'].values())
            if elapsed > MOVE_SECONDS or (arrived and elapsed > 20.0):
                S['phase'], S['mark'] = 'settle', S['t']
                log(f'movement over after {elapsed:.0f} s, all arrived {arrived}')
        elif phase == 'settle':
            sample()
            if S['t'] - S['mark'] > 8.0:
                world = game_world()
                out = {}
                for key, (x, tree, vehicle, expected) in LANES.items():
                    track = S['track'].get(key, {})
                    crushed = track.get('crush') is not None
                    if expected == 'crush':
                        ok = crushed and track.get('cross_side') is not None and abs(track['cross_side']) < 150
                    else:
                        ok = (not crushed) and alive(S['trees'][key]) and track.get('cross_side') is not None and track.get('max_side_near', 0) > 100
                    out[key] = dict(tree=tree, vehicle=vehicle, expected=expected, passed=bool(ok), crushed=crushed, tree_alive_at_end=alive(S['trees'][key]),
                                    vehicle_crossed_y0_at_dx=track.get('cross_side'), vehicle_max_side_offset_near_tree=round(track.get('max_side_near', 0)),
                                    vehicle_last=track.get('last'), crush=track.get('crush'), actor_gone_s=track.get('gone_at'))
                S['result']['lanes'] = out
                S['result']['paths_after'] = {k: across_paths(world, k) for k in LANES}
                for key, row in out.items():
                    log(f'{key} verdict {json.dumps(row)}')
                    log(f'{key} paths after {json.dumps(S["result"]["paths_after"][key])}')
                S['result']['all_passed'] = all(r['passed'] for r in out.values())
                log(f'ALL PASSED {S["result"]["all_passed"]}')
                S['phase'], S['mark'] = 'end_pic', S['t']
        elif phase == 'end_pic' and S['t'] - S['mark'] > 1.0:
            shoot('lanes_after')
            S['lanes_done'] = True
            S['phase'], S['mark'], S['holeshots'], S['shot_at'] = 'holes', S['t'], [], None
        elif phase == 'end_wait' and S['t'] - S['mark'] > 2.5:
            finish()
    except Exception as error:  # noqa: BLE001
        log(f'ERROR {phase}: {error!r}')
        finish()
    if S['t'] > 700.0 and S['phase'] != 'done':
        log('timeout')
        finish()


os.makedirs(ROOT, exist_ok=True)
unreal.register_slate_post_tick_callback(tick)
log('script loaded')

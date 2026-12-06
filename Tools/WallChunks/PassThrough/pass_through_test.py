"""Throwaway-editor test of shells through walls (Docs/Environment/WallChunkDamage.md "Shells through walls").
Launch: sh D:/UE5Projects/RTS_Survival/Source/Tools/WallChunks/PassThrough/run_pass_through_test.sh <run> [timeout_s]
Never the shared editor, never a mission map (RTS_ToCopySmall).
Lanes along world X, walls run along X, shooters 18 m in front (+Y) of the first wall, a second wall 8 m behind it:
  A Pz IV G (75 mm) attacks the first Soviet wall: its AP punches through and hits the second wall.
  B Luchs (20 mm) attacks the first Soviet wall: its first hits do not go through (sustained fire on one spot grows a
    hole until it does, so the wall behind may be hit late in the run).
  C like A, but the wall behind is opened first (debug hits): shells pass its openings without damaging it.
  D Pz IV G attacks a concrete fence (field mode) with a Rus wall behind it.
  E Pz IV G attacks a walkable wall (slot mode, grid) with a Rus wall behind it.
Also checks the pass-through flag on a Soviet child wall and a concrete fence. Grep RTS_WALL_PASS in the editor log
for every punch (calibre, shell, through) and every pass through an opening.
Results: Saved/WallChunks/PassThrough/<run>/result.json
"""
import json
import os
import unreal

RUN = os.environ.get('PASS_RUN', 'run')
ROOT = f'D:/UE5Projects/RTS_Survival/Saved/WallChunks/PassThrough/{RUN}/'
WALLS = '/Game/RTS_Survival/Blueprints/Buildings/Walls/RusWalls/'
MIL = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/ConcreteWall/'
WALKABLE = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/WalkableWall/'
EDITOR_LOG = f'D:/UE5Projects/RTS_Survival/Saved/WallChunks/PassThrough/{RUN}/editor.log'
V = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/'
VEHICLES = {
    'PzIV_G': V + 'Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C',
    'Luchs': V + 'Ger_Light/PanzerII_Luchs/Ger_Vehicle_PanzerII_Luchs.Ger_Vehicle_PanzerII_Luchs_C',
}
WALL_BP = 'Rus_Wall_Concrete_Long'
# The wall's middle sits on the lane x with this actor offset (see Breach/wall_breach_test.py).
WALL_OFFSET = 1130
ROW_Y = -10000.0
SHOOTER_DY = 1800.0
BEHIND_DY = -800.0
LANES = {'A_pz4_ap': (-6000.0, 'PzIV_G'), 'B_luchs_20mm': (6000.0, 'Luchs'), 'C_opened_behind': (-18000.0, 'PzIV_G'),
         'D_fence': (18000.0, 'PzIV_G'), 'E_walkable': (30000.0, 'PzIV_G')}
# Lanes whose front (target) is not a Rus long wall: (folder, Blueprint), centred on the lane by its bounds.
FRONT_OVERRIDE = {'D_fence': (MIL, 'BP_Dest_Military_ConcreteFence_1'),
                  'E_walkable': (WALKABLE, 'BP_Military_Dest_WalkableWall_Middle')}
FLAG_CHECKS = [(WALLS, 'Rus_Wall_Concrete_Long_Soviet', -20000.0), (MIL, 'BP_Dest_Military_ConcreteFence_1', 20000.0)]
FIRE_SECONDS = 60.0
S = {'phase': 'wait_load', 't': 0.0, 'mark': 0.0, 'log': [], 'result': {}}


def log(message):
    S['log'].append(f'{S["t"]:.1f} {message}')
    unreal.log('PASSTEST ' + message)


def finish():
    try:
        os.makedirs(ROOT, exist_ok=True)
        json.dump(dict(log=S['log'], result=S['result']), open(ROOT + 'result.json', 'w'), indent=1, default=str)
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


def ground_z(world, x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit and hit.to_tuple()[0] else 0.0


def set_owner(actor, player):
    comp = actor.get_component_by_class(unreal.RTSComponent) if actor else None
    if comp is not None:
        comp.set_editor_property('owning_player', player)
    return comp is not None


def place_all():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    wall_cls = unreal.load_class(None, f'{WALLS}{WALL_BP}.{WALL_BP}_C')
    for key, (x, vehicle) in LANES.items():
        for dy in (0.0, BEHIND_DY):
            y = ROW_Y + dy
            if dy == 0.0 and key in FRONT_OVERRIDE:
                folder, bp = FRONT_OVERRIDE[key]
                front = actors.spawn_actor_from_class(unreal.load_class(None, f'{folder}{bp}.{bp}_C'),
                                                      unreal.Vector(x, y, ground_z(world, x, y + 1500)),
                                                      unreal.Rotator(0, 0, 0))
                centre_along_x(front, x, y)
                set_owner(front, 2)
                continue
            wall = actors.spawn_actor_from_class(wall_cls, unreal.Vector(x + WALL_OFFSET, y, ground_z(world, x, y + 1500)),
                                                 unreal.Rotator(0, 0, 0))
            set_owner(wall, 2)
        y = ROW_Y + SHOOTER_DY
        tank = actors.spawn_actor_from_class(unreal.load_class(None, VEHICLES[vehicle]),
                                             unreal.Vector(x, y, ground_z(world, x, y) + 50), unreal.Rotator(0, 0, -90))
        log(f'{key}: placed walls and {vehicle} owner set {set_owner(tank, 1)}')
    for folder, bp, x in FLAG_CHECKS:
        cls = unreal.load_class(None, f'{folder}{bp}.{bp}_C')
        actor = actors.spawn_actor_from_class(cls, unreal.Vector(x, ROW_Y - 6000, ground_z(world, x, ROW_Y - 6000)),
                                              unreal.Rotator(0, 0, 0))
        set_owner(actor, 2)


def centre_along_x(actor, x, y):
    """Turns the prop so it runs along X (faces the shooter on +Y) and puts its bounds centre on (x, y)."""
    _, extent = actor.get_actor_bounds(False)
    if extent.y > extent.x:
        actor.set_actor_rotation(unreal.Rotator(0, 0, 90), False)
    origin, extent = actor.get_actor_bounds(False)
    loc = actor.get_actor_location()
    actor.set_actor_location(unreal.Vector(loc.x + x - origin.x, loc.y + y - origin.y, loc.z), False, True)
    log(f'{actor.get_class().get_name()} centred, extent {extent}')


def holes_of(actor):
    return actor.get_component_by_class(unreal.WallHoleDamageComponent) if alive(actor) else None


def find_runtime(world):
    S['lanes'] = {}
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        name = actor.get_class().get_name()
        loc = actor.get_actor_location()
        for key, (x, _) in LANES.items():
            if name == WALL_BP + '_C' and abs(loc.x - x - WALL_OFFSET) < 50:
                role = 'front' if abs(loc.y - ROW_Y) < 50 else ('behind' if abs(loc.y - ROW_Y - BEHIND_DY) < 50 else None)
                if role:
                    S['lanes'].setdefault(key, {})[role] = actor
            if key in FRONT_OVERRIDE and name == FRONT_OVERRIDE[key][1] + '_C':
                origin, _ = actor.get_actor_bounds(False)
                if abs(origin.x - x) < 200 and abs(origin.y - ROW_Y) < 200:
                    S['lanes'].setdefault(key, {})['front'] = actor
        for folder, bp, x in FLAG_CHECKS:
            if name == bp + '_C' and abs(loc.x - x) < 50:
                holes = holes_of(actor)
                S['result'].setdefault('flags', {})[bp] = holes.get_editor_property('let_shells_pass_through') \
                    if holes else None
    for tank in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.TankMaster):
        loc = tank.get_actor_location()
        for key, (x, _) in LANES.items():
            if abs(loc.x - x) < 300 and abs(loc.y - ROW_Y - SHOOTER_DY) < 400:
                S['lanes'].setdefault(key, {})['shooter'] = tank
    found = {key: sorted(units) for key, units in S['lanes'].items()}
    log(f'runtime {found} flags {S["result"].get("flags")}')


def wall_state(actor):
    holes = holes_of(actor)
    return dict(alive=alive(actor), health=actor.get_editor_property('health') if alive(actor) else None,
                holes=holes.get_hole_count() if holes else None,
                removed=round(holes.get_removed_face_share(), 4) if holes else None,
                pass_flag=holes.get_editor_property('let_shells_pass_through') if holes else None)


def open_wall(actor, x):
    """Debug hits (no health cap) over the stretch the lane's shells cross, so the wall behind is open there."""
    holes = holes_of(actor)
    if holes is None:
        return 0.0
    y = actor.get_actor_location().y
    base = actor.get_actor_location().z
    removed = 0.0
    for i in range(14):
        for j in range(4):
            removed += holes.debug_fire_test_hit(unreal.Vector(x - 1100 + i * 110, y + 30, base + 150 + j * 110),
                                                 unreal.Vector(0, -1, 0), 150)
    return removed


def log_lines(marker):
    try:
        with open(EDITOR_LOG, encoding='utf-8', errors='replace') as handle:
            return [line.strip()[-260:] for line in handle if marker in line]
    except OSError:
        return []


def tick(delta):
    S['t'] += delta
    if S['phase'] == 'done' or S.get('busy'):
        return
    S['busy'] = True
    try:
        step()
    finally:
        S['busy'] = False


def step():
    phase = S['phase']
    try:
        if phase == 'wait_load' and S['t'] > 15.0:
            place_all()
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'wait_pie', S['t']
        elif phase == 'wait_pie':
            world = game_world()
            if world is not None and S['t'] - S['mark'] > 12.0:
                unreal.GameplayStatics.set_game_paused(world, False)
                find_runtime(world)
                behind = S['lanes'].get('C_opened_behind', {}).get('behind')
                if alive(behind):
                    removed = open_wall(behind, LANES['C_opened_behind'][0])
                    log(f'C: behind wall opened, removed {removed:.1f} m2, state {wall_state(behind)}')
                for key, units in S['lanes'].items():
                    S['result'].setdefault('start', {})[key] = {r: wall_state(units[r]) for r in ('front', 'behind')
                                                                if r in units}
                    shooter = units.get('shooter')
                    if alive(shooter) and alive(units.get('front')):
                        log(f'{key}: AttackActor -> {shooter.attack_actor(units["front"], True)}')
                log(f'start {json.dumps(S["result"]["start"], default=str)}')
                S['phase'], S['mark'] = 'firing', S['t']
        elif phase == 'firing' and S['t'] - S['mark'] > FIRE_SECONDS:
            end = {}
            for key, units in S['lanes'].items():
                end[key] = {r: wall_state(units[r]) for r in ('front', 'behind') if r in units}
            S['result']['end'] = end
            log(f'end {json.dumps(end, default=str)}')
            start = S['result']['start']

            def behind_hit(key):
                before = start.get(key, {}).get('behind', {}).get('health')
                after = end.get(key, {}).get('behind', {})
                return after.get('alive') is False or (before is not None and after.get('health') is not None
                                                       and after['health'] < before)

            flags = S['result'].get('flags', {})
            punches = log_lines('RTS_WALL_PASS')
            luchs = [line for line in punches if 'calibre=20 ' in line and 'Y=-9999' in line]
            openings = [line for line in punches if 'through opening' in line]
            S['result']['log_counts'] = dict(
                opening_passes=len(openings),
                fence_punches=[line[line.find('calibre'):] for line in punches if 'ConcreteFence_1' in line],
                walkable_punches=[line[line.find('calibre'):] for line in punches if 'WalkableWall_Middle' in line])
            log(f'log counts {json.dumps(S["result"]["log_counts"])}')
            c_behind_before = start.get('C_opened_behind', {}).get('behind', {}).get('health')
            c_behind_after = end.get('C_opened_behind', {}).get('behind', {}).get('health')
            # Informational: a shell that misses the opened stretch punches the wall normally.
            S['result']['c_behind_health'] = dict(before=c_behind_before, after=c_behind_after)
            checks = dict(
                c_opening_passes=len(openings) > 0,
                d_fence_punched=bool(S['result']['log_counts']['fence_punches']),
                e_walkable_punched=bool(S['result']['log_counts']['walkable_punches']),
                a_front_holed=(end.get('A_pz4_ap', {}).get('front', {}).get('holes') or 0) > 0,
                a_behind_hit=behind_hit('A_pz4_ap'),
                b_front_holed=(end.get('B_luchs_20mm', {}).get('front', {}).get('holes') or 0) > 0,
                b_first_hits_stopped=len(luchs) >= 10 and not any('through=1' in line for line in luchs[:10]),
                flags_set=bool(flags) and all(flags.values()))
            S['result']['checks'] = checks
            S['result']['all_passed'] = all(checks.values())
            log(f'checks {json.dumps(checks)}')
            log(f'ALL PASSED {S["result"]["all_passed"]}')
            finish()
    except Exception as error:  # noqa: BLE001
        log(f'ERROR {phase}: {error!r}')
        finish()
    if S['t'] > 300.0 and S['phase'] != 'done':
        log('timeout')
        finish()


unreal.register_slate_post_tick_callback(tick)
log('script loaded')

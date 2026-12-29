"""End-to-end test of the climbable Berlin ruins C1-C6 (throwaway editor on RTS_ToCopySmall, never saved, no graphics needed).
The ruins and squads come from the level UT_ClimbableRuins, made by climbable_ruin_map.py: an editor without graphics cannot place actors.
Launch (through ParisMap/run_locked.py ue <owner> --debuggame):
  BREACH_SCRIPT=climbable_ruin_test.py BREACH_EXTRA="-nullrhi -NoSound" sh run_breach_test.sh climb [timeout_s]
CLIMB_ONLY=C1,C2 tests some. Every ruin stands yawed 90 degrees in a lane of its own (its street side looks to world +Y):
1. PATHS  infantry gets to every upstairs cover point, whole path, from the yard and from the street; tanks find no navmesh up there.
2. COVER  every upstairs point is published by the cover finder.
3. SQUAD  a squad ordered to the top floor arrives, sits in cover there and hits the enemy squad, which is held in the street 20 m away.
4. FALL   tank (Tiger drives through), shells (88 mm along the wall under the floor) or death (the ruin is killed): all floors
          come down, nobody lives upstairs, and there is no way up any more.
CLIMB_PICTURES=1 (graphics card: run_locked.py gpu ..., BREACH_EXTRA="-RenderOffscreen -UseFixedTimeStep -FPS=30") also takes pictures:
<ruin>_street / _yard / _floor before, then one ruin after the other comes down with a picture every 0.25 s.
Results: Saved/WallChunks/Breach/<run>/result.json; the last lines of the log are PASS / FAIL per check."""
import json
import math
import os

import unreal

SOURCE = open('D:/UE5Projects/RTS_Survival/Source/Tools/WallChunks/Breach/berlin_ruin_breach_test.py').read()
exec(SOURCE.split('unreal.register_slate_post_tick_callback')[0])

TABLE = json.load(open('D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinRuinKit/Model/Climbable/climbable.json'))
WAYS = dict(pair.split(':') for pair in os.environ.get('CLIMB_WAYS', 'C1:tank,C2:shells,C3:death,C4:tank,C5:shells,C6:death').split(','))
only = [c for c in os.environ.get('CLIMB_ONLY', '').split(',') if c]
ROWS = {k: v for k, v in TABLE.items() if not only or k in only}
LANE_X = {k: -10000 + 4000 * i for i, k in enumerate(TABLE)}
PLAYER_SQUAD = '/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C'
ENEMY_SQUAD = '/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C'
SQUAD_Y, ENEMY_Y, TANK_Y = -1500.0, 2600.0, 3300.0
TANK_WAIT_Y = 14000.0     # out of range: a Tiger that waited behind the enemies shot the floors down with its 88
HOLD_Y = 2000.0
FALL_VIEW = {'C4': 'street', 'C6': 'floor'}
CLIMB_VIEW = 'C4'     # whose climb the pictures show
LAMP_TAG = 'ClimbLamp'     # lights for the pictures, dark until light_up
ROUNDS, ROUND_SECONDS = (1, 25.0) if os.environ.get('CLIMB_PICTURES') else (int(os.environ.get('CLIMB_ROUNDS', 5)), 22.0)
CLIMB_SECONDS, FALL_SECONDS = 25.0 if os.environ.get('CLIMB_PICTURES') else 60.0, 45.0
UPSTAIRS = 250.0
ROW_MAP = '/Game/RTS_Survival/Maps/UnitTests/UT_ClimbableRuins'
PICTURES = os.environ.get('CLIMB_PICTURES') == '1'
PICTURE_SECONDS = {'tank': 15.0, 'shells': 11.0, 'death': 7.0}
S.update(checks=[], ruins={}, squads={}, enemies={})


def check(key, what, good, detail=''):
    S['checks'].append([key, what, bool(good), str(detail)])
    log(f'{"PASS" if good else "FAIL"} {key} {what} {detail}')


def at(key, local, lift=0.0):
    return unreal.Vector(LANE_X[key] - local[1], local[0], S['ground'][key] + (local[2] if len(local) > 2 else 0.0) + lift)


def place_climbables():
    """Called by climbable_ruin_map.py."""
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for key, row in ROWS.items():
        x = LANE_X[key]
        if not unreal.EditorAssetLibrary.does_asset_exist(f'{BP}BP_BerlinRuin_{row["piece"]}'):
            log('not built yet: ' + row['piece'])
            continue
        cls = unreal.load_class(None, f'{BP}BP_BerlinRuin_{row["piece"]}.BP_BerlinRuin_{row["piece"]}_C')
        actors.spawn_actor_from_class(cls, unreal.Vector(x, 0, ground_z(world, x, 1500)), unreal.Rotator(0, 0, 90))
        for path_name, y, yaw, player in ((PLAYER_SQUAD, SQUAD_Y, 90, 1), (ENEMY_SQUAD, ENEMY_Y, -90, 2)):
            squad = actors.spawn_actor_from_class(unreal.load_class(None, path_name), unreal.Vector(x, y, ground_z(world, x, y) + 100),
                                                  unreal.Rotator(0, 0, yaw))
            set_owner(squad, player)
        if WAYS[key] == 'tank':
            tank = actors.spawn_actor_from_class(unreal.load_class(None, VEHICLES['TigerH1']),
                                                 unreal.Vector(x, TANK_WAIT_Y, ground_z(world, x, TANK_WAIT_Y) + 50), unreal.Rotator(0, 0, -90))
            set_owner(tank, 1)
    for pitch, yaw in ((-50, 40), (-35, 160), (-35, 280)):
        lamp = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 5000), unreal.Rotator(0, pitch, yaw))
        lamp.set_editor_property('tags', [LAMP_TAG])
        part = lamp.get_component_by_class(unreal.DirectionalLightComponent)
        part.set_mobility(unreal.ComponentMobility.MOVABLE)
        part.set_editor_property('intensity', 0.0)
        part.set_editor_property('cast_shadows', False)
        part.set_editor_property('atmosphere_sun_light', False)
    actors.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0, 6000, 2000))
    actors.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 6100, 2000))
    log(f'placed {list(ROWS)}')


def find_climbables(world):
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        name, loc = actor.get_class().get_name(), actor.get_actor_location()
        for key, row in ROWS.items():
            if name == f'BP_BerlinRuin_{row["piece"]}_C' and abs(loc.x - LANE_X[key]) < 50:
                S['ruins'][key] = actor
    for tank in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.TankMaster):
        for key in ROWS:
            if abs(tank.get_actor_location().x - LANE_X[key]) < 400 and WAYS[key] == 'tank':
                S['tanks'][key] = tank
    for squad in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.SquadController):
        loc = squad.get_actor_location()
        for key in ROWS:
            if abs(loc.x - LANE_X[key]) < 1200:
                S['squads' if loc.y < 0 else 'enemies'].setdefault(key, squad)
    log(f'ruins {sorted(S["ruins"])} squads {sorted(S["squads"])} enemies {sorted(S["enemies"])} tanks {sorted(S["tanks"])}')


def set_up_camera(world):
    comp = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.SceneCapture2D)[0].capture_component2d
    S['capture'] = comp.get_owner()
    S['rt'] = unreal.RenderingLibrary.create_render_target2d(world, 1600, 900, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    for name, value in dict(texture_target=S['rt'], capture_source=unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR, capture_every_frame=False,
                            capture_on_movement=False, fov_angle=62.0).items():
        comp.set_editor_property(name, value)
    S['capture'].root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        if actor.get_class().get_name().startswith('BP_FogOfWar_Manager'):
            for fog in actor.get_components_by_class(unreal.PostProcessComponent):
                fog.set_editor_property('enabled', False)


def light_up(world):
    """The test map is a desert at dusk: grey daylight instead, with light in the shade, so that the insides can be judged."""
    white = unreal.LinearColor(1.0, 0.97, 0.93, 1.0)
    suns = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.DirectionalLight)
    lamps = [sun for sun in suns if sun.actor_has_tag(LAMP_TAG)]
    strength = 6.0
    for sun in suns:
        if sun not in lamps:
            light = sun.get_component_by_class(unreal.DirectionalLightComponent)
            strength = light.get_editor_property('intensity')
            light.set_light_color(white)
            light.set_atmosphere_sun_light(False)
    for lamp in lamps:
        lamp.get_component_by_class(unreal.DirectionalLightComponent).set_intensity(strength * 0.35)
    log(f'suns {len(suns)} lamps {len(lamps)} strength {strength}')
    for fog in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.ExponentialHeightFog):
        fog.set_actor_hidden_in_game(True)


def views(key):
    high = 1.0 if key in ('C1', 'C2', 'C6') else 1.25
    return {'yard': (at(key, (-1650 * high, 950 * high, 1250 * high)), at(key, (-150, 0, 380))),
            'street': (at(key, (1750 * high, -900 * high, 800 * high)), at(key, (0, 0, 400 * high))),
            'floor': (at(key, (-1050, -750, 1080)), at(key, (-150, 60, 480)))}


def look_from(key, name):
    eye, look = views(key)[name]
    camera = unreal.GameplayStatics.get_all_actors_of_class(game_world(), unreal.CameraActor)[0]
    camera.set_actor_location(eye, False, True)
    camera.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(eye, look), True)
    unreal.GameplayStatics.get_player_controller(game_world(), 0).set_view_target_with_blend(camera)
    return eye, look


def soldiers(key, german=True):
    out = []
    for unit in unreal.GameplayStatics.get_all_actors_of_class(game_world(), unreal.SquadUnit):
        if alive(unit) and abs(unit.get_actor_location().x - LANE_X[key]) < 1900 and unit.get_class().get_name().startswith('Ger_Inf') == german:
            out.append(unit)
    return out


def health(unit):
    comp = unit.get_component_by_class(unreal.HealthComponent)
    return comp.get_editor_property('CurrentHealth') if comp else 0.0


def upstairs(key):
    return [u for u in soldiers(key) if u.get_actor_location().z - S['ground'][key] > UPSTAIRS + 80 and health(u) > 0]


def toughen():
    for key in ROWS:
        for unit in soldiers(key) + soldiers(key, False):
            comp = unit.get_component_by_class(unreal.HealthComponent)
            comp.set_max_health(50000.0)
            comp.set_current_health(50000.0)
    for tank in S['tanks'].values():
        comp = tank.get_component_by_class(unreal.HealthComponent)
        comp.set_max_health(500000.0)
        comp.set_current_health(500000.0)


def hold_enemies():
    """The enemy stays in the street: left alone he runs to the foot of the wall, where nobody upstairs can hit him."""
    placed = {}
    for unit in unreal.GameplayStatics.get_all_actors_of_class(game_world(), unreal.SquadUnit):
        if not alive(unit) or unit.get_class().get_name().startswith('Ger_Inf'):
            continue
        key = min(ROWS, key=lambda k: abs(unit.get_actor_location().x - LANE_X[k]))
        number = placed[key] = placed.get(key, -1) + 1
        # Time stands still for him: he can be shot at, but walks nowhere.
        unit.set_editor_property('custom_time_dilation', 0.0)
        S.setdefault('posts', {})[unit] = unreal.Vector(LANE_X[key] - 300 + 150 * number, HOLD_Y, S['ground'][key] + 100)
    send_back()
    log(f'enemies held {placed}')


def send_back():
    """Every tick: a soldier who snaps to cover at the foot of the wall is the nearest target, in dead ground."""
    for unit, post in S.get('posts', {}).items():
        if alive(unit) and (unit.get_actor_location() - post).length() > 60:
            unit.set_actor_location(post, False, True)


def cover_finder():
    world = game_world()
    for sub in unreal.ObjectIterator(unreal.RTSCoverFinderWorldSubsystem):
        if sub.get_world() == world:
            return sub
    raise RuntimeError('no cover finder in the game world')


def way_up(key, start, point, agent='Character'):
    """A whole path that really ends at the height of the point."""
    world = game_world()
    goal = at(key, point, 10)
    p = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, start, goal, S['nav'].get(agent), unreal.load_class(None, FILTERS[agent]))
    pts = list(p.get_editor_property('path_points')) if p else []
    return bool(pts) and not p.is_partial() and (pts[-1] - goal).length() < 90.0


def navmesh_at(key, point, agent):
    world = game_world()
    result = unreal.NavigationSystemV1.project_point_to_navigation(world, at(key, point, 10), S['nav'][agent], None, unreal.Vector(60, 60, 60)) \
        if hasattr(unreal.NavigationSystemV1, 'project_point_to_navigation') \
        else unreal.NavigationSystemV1.k2_project_point_to_navigation(world, at(key, point, 10), S['nav'][agent], None, unreal.Vector(60, 60, 60))
    return bool(result[0]) if isinstance(result, tuple) else result is not None and result is not False


def covers(key):
    return [(z['name'], c) for z in ROWS[key]['zones'] for c in z['cover']]


def before(key):
    yard, street = at(key, (-1100, 0, 0), 20), at(key, (1100, 0, 0), 20)
    points = covers(key)
    for name, start in (('yard', yard), ('street', street)):
        lost = [(z, c['at']) for z, c in points if not way_up(key, start, c['at'])]
        check(key, f'infantry way up from the {name}', not lost, f'{len(points) - len(lost)}/{len(points)} {lost[:4]}')
    for agent in ('LightTank', 'MediumTank', 'HeavyTank'):
        try:
            high = [c['at'] for _, c in points if navmesh_at(key, c['at'], agent)]
            check(key, f'no {agent} navmesh upstairs', not high, high[:3])
        except Exception as error:  # noqa: BLE001
            check(key, f'no {agent} navmesh upstairs', False, repr(error)[:200])
    published = list(cover_finder().find_cover_points_in_radius(at(key, (-250, 0, 360)), 1600.0))
    there = [p.get_editor_property('location') for p in published]
    others = [(round(l.y), round(LANE_X[key] - l.x), round(l.z - S['ground'][key]), str(p.get_editor_property('cover_type'))[:40]) for p, l in zip(published, there)
              if l.z - S['ground'][key] > 250 and not any((l - at(key, c['at'])).length() < 60 for _, c in points)]
    log(f'{key} other cover upstairs {others[:12]}')
    missing = [c['at'] for _, c in points if not any((l - at(key, c['at'])).length() < 60 for l in there)]
    check(key, 'cover points published', not missing, f'{len(points) - len(missing)}/{len(points)} {missing[:4]}')


def lanes(key):
    """From how many street-side cover points a standing soldier hits someone 20 m away in the street: over or through the wall."""
    points = [c['at'] for _, c in covers(key) if c['normal'][0] < -0.5]
    walls = [part for part in S['ruins'][key].get_components_by_class(unreal.MeshComponent)
             if part.get_name() == 'StaticMesh']     # what weapon traces hit; the walk meshes let them through
    check(key, 'its wall is there', len(walls) == 1, [w.get_name() for w in walls])
    closed = []
    for p in points:
        start, end = at(key, (p[0], p[1], p[2] + 160)), at(key, (2000, p[1] * 0.5, 110))
        hits = []
        for part in walls:
            hit = part.line_trace_component(start, end, True, False, False)
            hits.append(hit is not None and hit is not False)
            if hits[-1] and p is points[0]:
                log(f'{key} lane {part.get_name()} {part.get_class().get_name()} {[round(v) for v in (start.x, start.y, start.z, end.x, end.y, end.z)]} -> {str(hit)[:260]}')
        if any(hits):
            closed.append((round(p[0]), round(p[1]), round(p[2])))
    check(key, 'street cover can fire into the street', len(points) > 0 and len(closed) <= len(points) // 4, f'{len(points) - len(closed)}/{len(points)} closed {closed}')


def follow_squads():
    if S['t'] < S.get('next_follow', 0.0):
        return
    S['next_follow'] = S['t'] + 1.0
    for key in ROWS:
        for unit in soldiers(key, False):
            S.setdefault('hurt', {}).setdefault(key, {})[unit.get_name()] = round(50000 - health(unit))
        S.setdefault('trail', {}).setdefault(key, []).append(
            [(u.get_name()[-3:], round(u.get_actor_location().y), round(LANE_X[key] - u.get_actor_location().x), round(u.get_actor_location().z - S['ground'][key]),
              round(health(u))) for u in soldiers(key)])


def watch_edges():
    """Every tick while they climb and fight: nobody may leave a floor except over the stairs."""
    last = S.setdefault('last_seen', {})
    for key in ROWS:
        for unit in soldiers(key):
            loc = unit.get_actor_location()
            now = (round(loc.y), round(LANE_X[key] - loc.x), round(loc.z - S['ground'][key]), str(unit.character_movement.movement_mode)[14:24], round(S['t'], 2))
            seen = last.setdefault(unit.get_name(), [])
            in_the_air = now[2] - 98 > 120 and not any(lo[0] - 60 <= now[0] <= hi[0] + 60 and lo[1] - 60 <= now[1] <= hi[1] + 60
                                                       for lo, hi in (z['stand'] for z in ROWS[key]['zones']))
            # Off screen they take the stairs down in long steps, free fall between them: only beside stairs and floors is it a fall.
            in_the_air = in_the_air or (unit.get_velocity().z < -450 and now[2] - 98 > 90 and not any(
                lo[0] - 15 <= now[0] <= hi[0] + 15 and lo[1] - 15 <= now[1] <= hi[1] + 15 for lo, hi in (z['stand'] for z in ROWS[key]['zones'])))
            if in_the_air and unit.get_name() not in S.setdefault('fell_off', {}):
                S['fell_off'][unit.get_name()] = key
                move = unit.character_movement
                log(f'{key} {unit.get_name()} left his floor: {seen[-8:]} -> {now} velocity {move.velocity} mode {move.movement_mode}')
            seen.append(now)
            del seen[:-12]


def order_up(key):
    row = ROWS[key]
    top = row['zones'][-1]
    middle = [sum(c['at'][i] for c in top['cover']) / len(top['cover']) for i in range(3)]
    goal = min((c['at'] for c in top['cover']), key=lambda a: math.hypot(a[0] - middle[0], a[1] - middle[1]))
    if key != 'C4':
        # A click right under a window, past the edge of the floor's navmesh: the street below is nearer seen from above.
        front = min((c for c in top['cover'] if c['normal'][0] < -0.5), key=lambda c: abs(c['at'][1] - middle[1]))
        goal = [front['at'][0] + 25, front['at'][1], front['at'][2]]
    hit = unreal.SystemLibrary.line_trace_single(game_world(), at(key, goal, 200), at(key, goal, -200), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    height = hit.to_tuple()[4].z - S['ground'][key] if hit and hit.to_tuple()[0] else None
    check(key, 'a click lands on the top floor', height is not None and abs(height - goal[2]) < 30, height)
    # The way a right click orders them: every soldier gets his own place, planned around the click.
    accepted = unreal.MissionMapTestLibrary.map_test_order_planned_squad_move(S['squads'][key], at(key, goal, 5))
    check(key, 'the squad takes the order of a click up there', accepted, f'{goal}')


def order_down(key):
    """Back to where they came from, out of sight of the enemy."""
    accepted = unreal.MissionMapTestLibrary.map_test_order_planned_squad_move(S['squads'][key], at(key, (SQUAD_Y, 0, 0), 5))
    check(key, 'the squad takes the order back to the street', accepted)


def heights(key):
    return [round(u.get_actor_location().z - S['ground'][key] - 98) for u in soldiers(key) if health(u) > 0]


def next_round():
    """Up and down, over and over: what goes wrong once in ten climbs shows in one run."""
    number, up = S['round'], S['going_up']
    for key in ROWS:
        top = ROWS[key]['zones'][-1]['stand'][0][2]
        now = heights(key)
        good = all(h > top - 60 for h in now) if up else all(h < 60 for h in now)
        check(key, f'round {number}: all men {"on the top floor" if up else "back in the street"}', good and len(now) == S['result']['men'][key], now)
    if up and number == ROUNDS:
        return False
    S['going_up'] = not up
    S['round'] += 0 if up else 1
    for key in ROWS:
        (order_up if S['going_up'] else order_down)(key)
    return True


def report_squad(key):
    men = [u for u in soldiers(key) if health(u) > 0]
    up = upstairs(key)
    held = [u for u in up if u.get_is_holding_cover_point()] if hasattr(unreal.SquadUnit, 'get_is_holding_cover_point') else None
    where = [(round(u.get_actor_location().y), round(LANE_X[key] - u.get_actor_location().x), round(u.get_actor_location().z - S['ground'][key])) for u in men]
    check(key, 'squad is upstairs', len(men) > 0 and len(up) == len(men), f'{len(up)}/{len(men)} at {where}')
    near = 0
    for unit in up:
        loc = unit.get_actor_location()
        near += any(math.hypot(loc.x - at(key, c['at']).x, loc.y - at(key, c['at']).y) < 70 and abs(loc.z - at(key, c['at']).z) < 160 for _, c in covers(key))
    check(key, 'soldiers in cover upstairs', near > 0, f'{near} on points, holding {None if held is None else len(held)}')
    hurt = list(S.get('hurt', {}).get(key, {}).values())
    check(key, 'nobody fell off a floor', key not in S.get('fell_off', {}).values(), [n for n, k in S.get('fell_off', {}).items() if k == key])
    log(f'{key} enemies at {[(round(u.get_actor_location().y), round(LANE_X[key] - u.get_actor_location().x)) for u in soldiers(key, False)]}')
    check(key, 'they hit the enemy from there', any(0 < h < 40000 for h in hurt), hurt)
    S['result'].setdefault('upstairs_before', {})[key] = len(up)


def end_firefight(key):
    for man in soldiers(key, german=False):
        unreal.GameplayStatics.apply_damage(man, 1.0e6, None, None, unreal.DamageType)


def bring_down(key):
    way = WAYS[key]
    ruin = S['ruins'][key]
    end_firefight(key)
    if way == 'tank':
        start = at(key, (TANK_Y, 0, 0), 50)
        S['tanks'][key].set_actor_location(start, False, True)
        S['tanks'][key].move_to_location(at(key, (-2400, 0, 0), 20), True, unreal.Rotator(0, 0, -90), False)
    elif way == 'death':
        unreal.GameplayStatics.apply_damage(ruin, 1.0e7, None, None, unreal.DamageType)
    log(f'{key} brought down by {way}, {len(upstairs(key))} men upstairs')


def fire_shell(key, shot):
    """A salvo that walks along the street front, just under the first floor."""
    holes = S['ruins'][key].get_component_by_class(unreal.WallHoleDamageComponent)
    front = 300.0 if key == 'C5' else 0.0
    across = -420 + 85 * shot
    if across <= 480:
        holes.debug_fire_test_hit(at(key, (front + 30, across, 330)), unreal.Vector(0, -1, 0), 88.0)


def after(key):
    ruin = S['ruins'][key]
    count = len(ROWS[key]['zones'])
    if alive(ruin):
        part = ruin.get_component_by_class(unreal.ClimbableRuinComponent)
        fallen = [part.get_has_zone_fallen(i) for i in range(count)]
        check(key, f'all floors fell ({WAYS[key]})', all(fallen), fallen)
    else:
        check(key, f'all floors fell ({WAYS[key]})', True, 'ruin is gone')
    left = upstairs(key)
    check(key, 'nobody lives upstairs', not left, [round(u.get_actor_location().z - S['ground'][key]) for u in left])
    men = [u for u in soldiers(key) if health(u) > 0]
    check(key, 'the squad fell to its death', S['result']['upstairs_before'].get(key, 0) > 0 and
          len(men) + S['result']['upstairs_before'][key] <= S['result']['men'][key], f'{len(men)} of {S["result"]["men"][key]} left')
    ways = [c['at'] for _, c in covers(key) if way_up(key, at(key, (-1100, 0, 0), 20), c['at'])]
    check(key, 'no way up any more', not ways, ways[:3])


def film_falls():
    now = unreal.GameplayStatics.get_time_seconds(game_world())
    if S['lane'] is None:
        if not S['queue']:
            S['phase'], S['mark'], S['shots'] = 'falling', S['t'] - FALL_SECONDS + 5.0, 99
            return
        S.update(lane=S['queue'].pop(0), began=now + 6.0, next=now + 6.0, frame=-1, shots=0)
        end_firefight(S['lane'])
        look_from(S['lane'], 'yard')
        return
    key = S['lane']
    if now < S['began'] - 0.5:
        return
    if S['frame'] < 0:
        for name in views(key):
            aim_and_shoot(f'{key}_{name}', *views(key)[name])
        S['frame'] = 0
        S['began'] = S['next'] = now
        bring_down(key)
    if WAYS[key] == 'shells' and now - S['began'] > 0.6 * S['shots'] and S['shots'] < 12 and alive(S['ruins'][key]):
        fire_shell(key, S['shots'])
        S['shots'] += 1
    if now >= S['next']:
        aim_and_shoot(f'{key}_fall_{S["frame"]:02d}', *views(key)[FALL_VIEW.get(key, 'yard')])
        S['frame'] += 1
        S['next'] = now + 0.25
    if now - S['began'] > PICTURE_SECONDS[WAYS[key]]:
        S['lane'] = None


def step():
    phase = S['phase']
    try:
        if phase == 'wait_load' and S['t'] > 15.0:
            S['phase'] = 'placing'
            level = unreal.EditorLevelUtils.add_level_to_world(unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world(), ROW_MAP,
                                                               unreal.LevelStreamingAlwaysLoaded)
            log(f'row level {level}')
            unreal.SystemLibrary.execute_console_command(unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world(), 'RebuildNavigation')
            S['phase'], S['mark'] = 'editor_nav', S['t']
        elif phase == 'editor_nav' and S['t'] - S['mark'] > 5.0:
            editor_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            if nav_building(editor_world) and S['t'] - S['mark'] < 150.0:
                return
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'wait_pie', S['t']
        elif phase == 'wait_pie':
            world = game_world()
            if world is not None and S['t'] - S['mark'] > 20.0:
                unreal.GameplayStatics.set_game_paused(world, False)
                find_climbables(world)
                S['ground'] = {k: ground_z(world, LANE_X[k], 1500) for k in ROWS}
                S['phase'], S['mark'] = 'settle', S['t']
            elif S['t'] - S['mark'] > 200.0:
                log('FAIL all pie never started')
                finish()
        elif phase == 'settle' and S['t'] - S['mark'] > 10.0:
            S['nav'] = navmeshes(game_world())
            log(f'navmeshes { {k: v.get_name() for k, v in S["nav"].items()} }')
            toughen()
            hold_enemies()
            man = soldiers(list(ROWS)[0])[0]
            log(f'soldier capsule {man.capsule_component.get_scaled_capsule_radius()} step {man.character_movement.get_editor_property("max_step_height")}')
            S['result']['men'] = {k: len(soldiers(k)) for k in ROWS}
            for key in ROWS:
                before(key)
                lanes(key)
                order_up(key)
            S.update(phase='rounds', mark=S['t'], round=1, going_up=True)
            if PICTURES:
                set_up_camera(game_world())
                light_up(game_world())
                look_from(CLIMB_VIEW, 'yard')
                S['climb_shot'] = 0
        elif phase == 'rounds':
            send_back()
            follow_squads()
            watch_edges()
            if PICTURES and S['climb_shot'] < 12 and S['t'] - S['mark'] > 1.5 * S['climb_shot']:
                # On screen men move in short steps, unlike in the runs without graphics.
                aim_and_shoot(f'{CLIMB_VIEW}_climb_{S["climb_shot"]:02d}', *views(CLIMB_VIEW)['yard'])
                S['climb_shot'] += 1
            if S['t'] - S['mark'] > ROUND_SECONDS:
                S['mark'] = S['t']
                if not next_round():
                    S['phase'] = 'climbing'
        elif phase == 'climbing' and S['t'] - S['mark'] <= CLIMB_SECONDS:
            send_back()
            follow_squads()
            watch_edges()
        elif phase == 'climbing':
            S['result']['trail'] = S.get('trail')
            for key in ROWS:
                report_squad(key)
            S['phase'], S['mark'], S['shots'], S['queue'], S['lane'] = 'falling', S['t'], 0, list(ROWS), None
            if PICTURES:
                S['phase'] = 'pictures'
            else:
                for key in ROWS:
                    bring_down(key)
        elif phase == 'pictures':
            film_falls()
        elif phase == 'falling':
            if S['t'] - S['mark'] > 0.6 * S['shots'] and S['shots'] < 12:
                for key in ROWS:
                    if WAYS[key] == 'shells' and alive(S['ruins'][key]):
                        fire_shell(key, S['shots'])
                S['shots'] += 1
            if S['t'] - S['mark'] > FALL_SECONDS:
                for key in ROWS:
                    after(key)
                bad = [c for c in S['checks'] if not c[2]]
                S['result']['checks'] = S['checks']
                log(f'SUMMARY {len(S["checks"]) - len(bad)} passed, {len(bad)} failed')
                finish()
    except Exception as error:  # noqa: BLE001
        import traceback
        log(f'FAIL all {phase}: {error!r} {traceback.format_exc()[-600:]}')
        finish()
    if S['t'] > 900.0 and S['phase'] != 'done':
        log('FAIL all timeout')
        finish()


unreal.register_slate_post_tick_callback(tick)
log('script loaded')

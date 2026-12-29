"""berlin_ruin_fall_test.py on the ruins that stand on a mission map, for its light and dust colour. Read only: nothing is placed or saved.
Launch: FALL_SETUP=1 [FALL_MAP=/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin] BREACH_SCRIPT=berlin_ruin_fall_map.py (rest as there)."""
SOURCE_TEST = open('D:/UE5Projects/RTS_Survival/Source/Tools/WallChunks/Breach/berlin_ruin_fall_test.py').read()
exec(SOURCE_TEST.split('unreal.register_slate_post_tick_callback(tick)')[0])

ALL = {
    'shells_B2': (0, 'B2_Facade2St_A', dict(shells=(88, 190, 240, 80)), 8.0),
    'shells_B3': (0, 'B3_Facade4St', dict(shells=(122, 650, 300, 100)), 8.0),
    'kill_B4': (0, 'B4_Firewall', dict(kill=True), 6.0),
    'kill_B1': (0, 'B1_Facade1St_A', dict(kill=True), 5.0),
    'kill_E5': (0, 'E5_Shell1St_A', dict(kill=True), 6.0),
}
LANES = {k: (x, piece, 0, 'TigerH1', 'look') for k, (x, piece, what, _) in ALL.items()}
S['order'] = [k for k in ALL if k in os.environ.get('FALL_LANES', ','.join(ALL)).split(',')]


def place_all():
    if os.environ.get('FALL_SETUP'):
        setup = {'__name__': 'berlin_fall_library'}
        exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit/ruin_fall_build.py').read(), setup)
        setup['configure_ruin_falls']([row[1] for row in ALL.values()], save=False)
    # The map comes after the settings: ruins that are already loaded keep the old ones.
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(os.environ.get('FALL_MAP', '/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin'))
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actors.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0, 3000, 2000)).tags = ['FallCamera']
    actors.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 3100, 2000))


def find_runtime(world):
    capture_only = dict(LANES)
    LANES.clear()
    exec_find(world)
    LANES.update(capture_only)
    ruins = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.DestructableEnvActor) if 'BerlinRuin' in a.get_class().get_name()]
    for key, (_, piece, _, _) in ALL.items():
        rows = [a for a in ruins if a.get_class().get_name() == f'BP_BerlinRuin_{piece}_C']
        # The one with the most open ground before it.
        rows.sort(key=lambda a: -min([(b.get_actor_location() - point(a, 1200, 0, 0)).length() for b in ruins if b != a]))
        if rows:
            S['walls'][key] = rows[0]
    log(f'{len(ruins)} ruins, picked {({k: str(w.get_actor_location()) for k, w in S["walls"].items()})}')


def point(wall, out, along, up):
    p = unreal.MathLibrary.transform_location(wall.get_actor_transform(), unreal.Vector(out, along, 0))
    return unreal.Vector(p.x, p.y, wall.get_actor_location().z + up)


def begin(key):
    what = ALL[key][2]
    S.update(lane=key, began=now(), next_picture=now(), frames=0, next_shell=now() + 0.5, shot=0)
    S['result'][key] = dict(max_active_heavy_dust=0, first_blow_seconds=None)
    wall = S['walls'][key]
    S.setdefault('walls_at', {})[key] = wall.get_actor_location()
    S['base'] = {f: point(wall, *f) for f in ((1900, 700, 1500), (0, 0, 300), (0, 0, 550))}
    camera = [c for c in unreal.GameplayStatics.get_all_actors_of_class(game_world(), unreal.CameraActor) if c.actor_has_tag('FallCamera')][0]
    camera.set_actor_location(S['base'][(1900, 700, 1500)], False, True)
    unreal.GameplayStatics.get_player_controller(game_world(), 0).set_view_target_with_blend(camera)
    S['kill_at'] = now() + 1.0 if what.get('kill') else None         # after the camera arrived: far falls get no smoke
    log(f'{key} begins at {now():.2f} hidden={wall.get_editor_property("hidden")} {json.dumps(wall_state(key))}')


def active_heavy_dust(key):
    """Ground smoke within 40 m of this ruin: the ruins stand anywhere on the map, not in lanes."""
    home, world, count = S['walls_at'][key], game_world(), 0
    for component in unreal.ObjectIterator(unreal.NiagaraComponent):
        if alive(component) and component.get_world() == world and component.is_active():
            system = component.get_asset()
            if system is not None and system.get_name() == HEAVY_DUST and (component.get_world_location() - home).length() < 4000:
                count += 1
    return count


def shoot(key):
    calibre, height, half, step_cm = ALL[key][2]['shells']
    along = -half + S['shot'] * step_cm
    if along > half or now() < S['next_shell']:
        return
    S['shot'] += 1
    S['next_shell'] = now() + 0.7
    wall = S['walls'][key]
    at, inside = point(wall, 30, along, height), point(wall, -70, along, height)
    wall.get_component_by_class(unreal.WallHoleDamageComponent).debug_fire_test_hit(at, inside - at, float(calibre))


def aim_and_shoot(name, eye, look):
    high = '3' in name[:9] or '4' in name[:9]
    exec_aim(name, S['base'][(1900, 700, 1500)], S['base'][(0, 0, 550 if high else 300)])


_parent = {}
exec(SOURCE.split('unreal.register_slate_post_tick_callback')[0], _parent)
_parent['S'] = S
_parent['LANES'] = LANES


def exec_find(world):
    _parent['find_runtime'](world)


def exec_aim(name, eye, look):
    _parent['aim_and_shoot'](name, eye, look)


ground_z = lambda *_: 0.0                        # noqa: E731
step_base = step


def step():
    world = game_world()
    if world is not None and S['phase'] == 'lanes':
        unreal.GameplayStatics.set_game_paused(world, False)
        if S.get('kill_at') and S['lane'] and now() >= S['kill_at']:
            S['kill_at'] = None
            unreal.GameplayStatics.apply_damage(S['walls'][S['lane']], 1.0e7, None, None, unreal.DamageType)
    step_base()


unreal.register_slate_post_tick_callback(tick)
log('script loaded')

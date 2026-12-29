"""Pictures of some swapped climbable ruins on the real map, in its own light, with a squad upstairs, and of one collapse.

    CLIMB_PY=climbable_map_pictures.py CLIMB_EXTRA="-RenderOffscreen" sh .../run_climbable_map_play.sh </Game map> <name>   (run_locked.py gpu)

Pictures: Saved/Berlin/climb/swap/pics/<ruin>_<view>.png, log lines CLIMB_PLAY."""
SOURCE = open('D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit/climbable_map_play.py', encoding='utf-8').read()
exec(SOURCE.split("def tick(_delta):")[0])

PICS = ROOT + 'Saved/Berlin/climb/swap/pics/'
SHOW = ('C3@', 'C1@7863', 'C2@21231', 'C4@', 'C5@403', 'C6@-6843')
VIEWS = {'yard': ((-1750, 1000, 1300), (-150, 0, 380)), 'yard2': ((-1750, -1000, 1300), (-150, 0, 380)), 'street': ((1900, -950, 900), (0, 0, 400)),
         'floor': ((-1050, -750, 1080), (-150, 60, 480))}
FALLS, FALL_VIEW, FALL_FRAMES = 'C3@', 'yard', 10
SETTLE = 4.0       # textures and shadows


def look(key, view):
    eye, target = (at(key, VIEWS[view][i]) for i in (0, 1))
    if 'camera' not in S:
        S['camera'] = unreal.MissionMapTestLibrary.map_test_spawn_actor(S['world'], unreal.CameraActor, eye, unreal.Rotator())
        S['camera'].camera_component.set_constraint_aspect_ratio(False)
    S['camera'].set_actor_location_and_rotation(eye, unreal.MathLibrary.find_look_at_rotation(eye, target), False, True)
    unreal.GameplayStatics.get_player_controller(S['world'], 0).set_view_target_with_blend(S['camera'])


def shoot(name):
    unreal.SystemLibrary.execute_console_command(S['world'], 'HighResShot 1920x1080 filename="%s%s.png"' % (PICS, name))


def order_all():
    for key, ruin in S['ruins'].items():
        if alive(ruin['squad']):
            top = [c['at'] for c in ruin['row']['zones'][-1]['cover']]
            unreal.MissionMapTestLibrary.map_test_order_planned_squad_move(ruin['squad'], at(key, top[len(top) // 2], 5))


def clear_view():
    for actor in of_class(unreal.Actor):
        if actor.get_class().get_name().startswith('BP_FogOfWar_Manager'):
            for fog in actor.get_components_by_class(unreal.PostProcessComponent):
                fog.set_editor_property('enabled', False)


def tick(_delta):
    try:
        world = S.get('world') or find_world()
        if world is None:
            return
        S['world'] = world
        if unreal.GameplayStatics.is_game_paused(world):
            unreal.GameplayStatics.set_game_paused(world, False)
        now = unreal.GameplayStatics.get_time_seconds(world)
        waited = now - S['mark']
        if S['phase'] == 'load' and now > 12.0:
            begin()
            clear_view()
            S.update(phase='squads', mark=now)
        elif S['phase'] == 'squads' and waited > 8.0:
            gather()
            order_all()
            keys = [k for want in SHOW for k in S['ruins'] if k.startswith(want)]
            S['jobs'] = [(k, v) for k in keys for v in VIEWS]
            S.update(phase='climb', mark=now)
        elif S['phase'] == 'climb' and waited > 45.0:
            look(*S['jobs'][0])
            S.update(phase='show', mark=now)
        elif S['phase'] == 'show' and waited > SETTLE:
            key, view = S['jobs'].pop(0)
            shoot('%s_%s' % (key.split('@')[0], view))
            S.update(phase='shown', mark=now)
        elif S['phase'] == 'shown' and waited > 0.5:
            if S['jobs']:
                look(*S['jobs'][0])
                S.update(phase='show', mark=now)
            else:
                S['fall'] = [k for k in S['ruins'] if k.startswith(FALLS)][0]
                look(S['fall'], FALL_VIEW)
                S.update(phase='ready', mark=now)
        elif S['phase'] == 'ready' and waited > SETTLE:
            unreal.GameplayStatics.apply_damage(S['ruins'][S['fall']]['actor'], 1.0e7, None, None, unreal.DamageType)
            S.update(phase='fall', mark=now, frame=0)
        elif S['phase'] == 'fall' and waited > 0.3 + 0.35 * S['frame']:
            shoot('fall_%02d' % S['frame'])
            S['frame'] += 1
            if S['frame'] == FALL_FRAMES:
                S.update(phase='end', mark=now)
        elif S['phase'] == 'end' and waited > 3.0:
            finish()
    except Exception:  # noqa: BLE001
        check('script', 'no error', False, traceback.format_exc()[-1500:])
        unreal.log_warning('CLIMB_PLAY ' + traceback.format_exc())
        finish()


os.makedirs(PICS, exist_ok=True)
HANDLE = unreal.register_slate_post_tick_callback(tick)

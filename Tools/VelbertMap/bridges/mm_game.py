"""In the running game (minimap_game.sh): MM_JOB=before|plate|ui. Saves pictures only.
all: every new photo of the map in the first 16 seconds.   plate: views of the game with the plate and without it (paused, so nothing else moves).   ui: ten vehicles and squads of each side for the pictures of -UISnapshot."""
import math
import os
import time
import unreal
JOB, OUT = os.environ['MM_JOB'], 'V:/RR_Velbert/bridges/minimap/%s/' % os.environ['MM_JOB']
os.makedirs(OUT, exist_ok=True)
S = {'t0': None, 'n': 0, 'last': -1, 'step': 0, 'units': False, 'free': None}
say = lambda *a: unreal.log_warning('VELMM ' + ' '.join(map(str, a)))
live = lambda cls: [o for o in unreal.ObjectIterator(cls) if 'Default__' not in o.get_path_name() and 'PersistentLevel' in o.get_path_name()]
VEH, SQ = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/', '/Game/RTS_Survival/Blueprints/Squads/'
OWN = [VEH + 'Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G', SQ + 'Ger/Squad_Ger_Mauser']; FOE = [VEH + 'Rus_Medium/T34/Rus_Vehicle_T3485_Soviet', SQ + 'Rus/Rus_Squad_ArmoredMosin']
SPOTS = [(-2500, -13500), (1500, -7500), (-13500, -12000), (-14600, 5200), (6000, 9000), (1500, 14500), (-8200, 14500), (12500, 29500), (21500, -9500), (13500, 1500)]      # hill 1, ramp, road, hill 2, hill 3, north road, open ground


def world():
    pc = live(unreal.PlayerController)
    return pc[0] if pc else None


def photo(w):
    gs = unreal.GameplayStatics.get_game_state(w)
    c = gs.get_component_by_class(unreal.MinimapTerrainCaptureComponent) if gs else None
    rt = c.get_minimap_terrain_render_target() if c else None
    if rt:
        t = time.time() - S['t0']
        unreal.RenderingLibrary.export_render_target(w, rt, OUT, 'photo_%04.1f.exr' % t)
        say('photo %.1f' % t)


def plate():
    return [a for a in live(unreal.Actor) if a.get_class().get_name() == 'BP_VEL_MapLayer_C']


def cam(w, at, pitch, yaw):
    if 'cam' not in S:
        S['cam'] = unreal.MissionMapTestLibrary.map_test_spawn_actor(w, unreal.CameraActor, unreal.Vector(0, 0, 4000), unreal.Rotator())
        S['cam'].camera_component.set_editor_property('constrain_aspect_ratio', False)
        S['cam'].camera_component.set_field_of_view(90.0)
    S['cam'].set_actor_location(unreal.Vector(*at), False, True)
    S['cam'].set_actor_rotation(unreal.Rotator(0.0, pitch, yaw), True)
    unreal.GameplayStatics.get_player_controller(w, 0).set_view_target_with_blend(S['cam'], 0.0)


VIEWS = {'above': ((0, 0, 32000), -89, 0), 'level': ((-30000, 0, 20050), -3, 0), 'up': ((-12000, -5000, 1500), 70, 20), 'widest': ((-15000, -20000, 7000), -55, 0), 'film': ((-24000, -26000, 900), -4, 40),
         'trestle30': ((2140, 4960, 3500), -53, 0), 'trestle15': ((3040, 4960, 2000), -46, 0)}


def start(w):
    for p in unreal.WidgetLibrary.get_all_widgets_of_class(w, unreal.W_StartGameWidget, False) or []:
        p.call_method('OnStartGameButtonClicked')                                 # what the player's click calls
    if unreal.GameplayStatics.is_game_paused(w):
        unreal.GameplayStatics.set_game_paused(w, False)
    say('started, paused', unreal.GameplayStatics.is_game_paused(w))


def shoot(w, name):
    say('view', name, S['cam'].get_actor_location(), 'camera at', unreal.GameplayStatics.get_player_camera_manager(w, 0).get_camera_location(), 'plate hidden', [a.get_editor_property('hidden') for a in plate()])
    unreal.SystemLibrary.execute_console_command(w, 'HighResShot 1280x720 filename="%s%s.png"' % (OUT, name))


def views():
    """(second, what). The camera only moves while the game runs: move, pause, picture with the plate, hide it, the same picture without it, go on."""
    pause = lambda on: (lambda w: unreal.GameplayStatics.set_game_paused(w, on))
    hide = lambda on: (lambda w: [a.set_actor_hidden_in_game(on) for a in plate()])
    fog = lambda w: [unreal.SystemLibrary.execute_console_command(w, c) for c in ('ShowFlag.PostProcessMaterial 0', 'DisableAllScreenMessages', 'showhud')]      # the fog of war paints everything black
    rows, t = [(17.0, start), (19.0, fog), (19.5, trace)], 21.0
    for n, v in VIEWS.items():
        for wait, what in ((0, lambda w, v=v: cam(w, *v)), (3.0, pause(True)), (1.0, lambda w, n=n: shoot(w, n + '_with')), (1.5, lambda w, n=n: shoot(w, n + '_again')), (1.5, hide(True)), (1.0, lambda w, n=n: shoot(w, n + '_without')),
                           (1.5, hide(False)), (0.3, pause(False))):
            t += wait
            rows.append((t, what))
    seen = lambda on: (lambda w: [say('control: capture only', c.get_editor_property('visible_in_scene_capture_only')) for a in plate() for c in a.get_components_by_class(unreal.StaticMeshComponent) if c.set_visible_in_scene_capture_only(on) is None])
    for wait, what in ((0.5, lambda w: cam(w, *VIEWS['above'])), (3.0, seen(False)), (1.5, lambda w: shoot(w, 'control_with')), (1.5, seen(True))):      # proof that the comparison would see the plate if it could be seen
        t += wait
        rows.append((t, what))
    return rows + [(t + 1, lambda w: unreal.SystemLibrary.execute_console_command(w, 'quit'))]


def trace(w):
    """Straight down through the plate on every trace channel; what is hit above 150 m."""
    for n in [k for k in dir(unreal.TraceTypeQuery) if k.startswith('TRACE_TYPE_QUERY')][:32]:
        hit = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(-9000, -3000, 30000), unreal.Vector(-9000, -3000, 15000), getattr(unreal.TraceTypeQuery, n), True, [], unreal.DrawDebugTrace.NONE, True)
        r = hit.to_tuple() if hit else None
        if r and r[0]:
            say('trace HIT', n, r[9] if len(r) > 9 else r)
    say('trace done')


def units(w):
    for k, (x, y) in enumerate(SPOTS):
        for side, kinds in (((-900, -700), OWN), ((900, 700), FOE)):
            path = kinds[k % 2]
            hit = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(x + side[0], y + side[1], 1600), unreal.Vector(x + side[0], y + side[1], -1500), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
            r = hit.to_tuple() if hit else None
            a = unreal.MissionMapTestLibrary.map_test_spawn_actor(w, unreal.load_object(None, '%s.%s_C' % (path, path.rsplit('/', 1)[1])), unreal.Vector(x + side[0], y + side[1], (r[4].z if r and r[0] else 0) + 60), unreal.Rotator())
            c = a.get_component_by_class(unreal.RTSComponent) if a else None
            say('unit', k, a.get_class().get_name() if a else None, 'owner', c.get_editor_property('owning_player') if c else None)


assert JOB in ('before', 'plate', 'ui')
STEPS = {'before': [(17.0, lambda w: unreal.SystemLibrary.execute_console_command(w, 'quit'))], 'plate': views(), 'ui': []}[JOB]


def tick(dt):
    w = world()
    if not w:
        return
    if S['t0'] is None:
        S['t0'] = time.time()
        say('begin', JOB, 'plates', len(plate()), 'at', [str(a.get_actor_location()) for a in plate()])
        for a in live(unreal.Actor):                                              # no mission and no films in this game
            if a.get_class().get_name() in ('BP_VelbertDirector_C', 'BP_MissionManager_C'):
                a.destroy_actor()
    t = time.time() - S['t0']
    if t < 16.0 and int(t / 0.75) != S['last']:
        S['last'] = int(t / 0.75)
        photo(w)
    if JOB == 'ui' and not unreal.GameplayStatics.is_game_paused(w):
        S['free'] = S['free'] or t
        if not S['units'] and t > S['free'] + 3:
            S['units'] = True
            units(w)
    while S['step'] < len(STEPS) and t >= STEPS[S['step']][0]:
        S['step'] += 1
        STEPS[S['step'] - 1][1](w)


def safe(dt):
    try:
        tick(dt)
    except Exception as e:
        say('PROBLEM', e)


H = unreal.register_slate_post_tick_callback(safe)

"""Pictures of a Paris street made of the kit, from the game camera. Throwaway editor on RTS_ToCopySmall, map never saved.

  python ../run_locked.py gpu paris-haussmann --debuggame -- sh haussmann_test.sh street
Two rows of ruins (with skirts) face each other over a 14 m street, a Pz IV and a T-34 stand in it for scale.
Pictures: Saved/Paris/haussmann/test/street/*.png
"""
import json
import math
import os

import unreal

SAVED = 'D:/UE5Projects/RTS_Survival/Saved/Paris/haussmann/'
OUT = SAVED + 'test/street/'
os.makedirs(OUT, exist_ok=True)
TABLE = {p['name']: p for p in json.load(open(SAVED + 'kit_table.json'))['pieces']}
HEAPS = {h['name']: h for h in json.load(open(SAVED + 'kit_table.json'))['heaps']}
TANK = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C'
# far row faces the camera (street front to +Y), near row stands low in front of it with its back to the camera
FAR = ['F1B_FacadeWhole16', 'F3B_Facade20', 'F2B_Facade12', 'F2C_Facade12', 'F1_FacadeWhole16', 'F3C_Facade20']
NEAR = ['C2_CornerLow', 'F5_FacadeLow12', 'F7_Stub8', 'B2_CollapsedBlock', 'F6_Gateway16', 'B3_ShellLow']
YARD = ['B1_BurnedShell', 'Y1_CourtBack', 'P2_PartyWallLow']
STREET = 1400.0
VIEWS = {   # name: (eye, look)
    'game_far_left': ((-3200, 2700, 3000), (-3200, 0, 100)), 'game_far_right': ((1800, 2700, 3000), (1800, 0, 100)),
    'game_wide': ((-600, 4300, 4300), (-600, 200, 0)), 'game_yard': ((-3000, 7200, 2600), (-3000, 4900, 100)),
    'game_near_back': ((0, 4400, 2800), (0, 2100, 0)), 'close_far': ((-1200, 1500, 900), (-2100, -200, 700)),
    'corner': ((-6500, 2300, 2400), (-5200, -200, 500)),
}
S = {'t': 0.0, 'mark': 0.0, 'phase': 'load', 'views': list(VIEWS.items())}


def ground(world, x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                 False, [], unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit and hit.to_tuple()[0] else 0.0


def place():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    S['z'] = z = ground(world, 0, 1000)

    def row(names, x, front_y, yaw):
        for name in names:
            p = TABLE[name]
            lo, hi, length = p['footprint_cm']['min'], p['footprint_cm']['max'], p['footprint_cm']['length_y']
            # yaw 90: local +X -> world +Y, local +Y -> world -X. yaw -90 mirrors both.
            s = 1 if yaw == 90 else -1
            px = x + (hi[1] if s == 1 else -lo[1])
            at = unreal.Vector(px, front_y - s * hi[0], z)
            rot = unreal.Rotator(roll=0, pitch=0, yaw=yaw)
            actors.spawn_actor_from_class(unreal.load_class(None, '%s.%s_C' % (p['blueprint'], p['blueprint'].rsplit('/', 1)[1])), at, rot)
            foot = actors.spawn_actor_from_class(unreal.StaticMeshActor, at, rot)
            foot.static_mesh_component.set_static_mesh(unreal.load_asset(p['skirt']))
            x += length + 15
    row(FAR, -6200, 0, 90)
    row(NEAR, -5600, STREET, -90)
    row(YARD, -5200, 5600, 90)
    for i, key in enumerate(HEAPS):
        h = HEAPS[key]
        actors.spawn_actor_from_class(unreal.load_class(None, '%s.%s_C' % (h['blueprint'], h['blueprint'].rsplit('/', 1)[1])),
                                      unreal.Vector(-3500 + 1800 * i, 750, z), unreal.Rotator(roll=0, pitch=0, yaw=40 * i))
    for x, yaw in ((-1000, 10), (2800, 175)):
        actors.spawn_actor_from_class(unreal.load_class(None, TANK), unreal.Vector(x, 700, z + 40), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
    S['camera'] = actors.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0, 3000, 3000))


def tick(delta):
    S['t'] += delta
    if S.get('busy') or S['phase'] == 'done':
        return
    wait = S['t'] - S['mark']
    try:
        if S['phase'] == 'load' and S['t'] > 15:
            S['phase'] = 'busy'
            place()
            S['phase'], S['mark'] = 'settle', S['t']
        elif S['phase'] == 'settle' and wait > 45:
            S['phase'], S['mark'] = 'aim', S['t']
        elif S['phase'] == 'aim' and wait > 2.5:
            if not S['views']:
                S['phase'] = 'done'
                unreal.SystemLibrary.quit_editor()
                return
            S['name'], (eye, look) = S['views'].pop(0)
            eye, look = unreal.Vector(eye[0], eye[1], eye[2] + S['z']), unreal.Vector(look[0], look[1], look[2] + S['z'])
            rot = unreal.MathLibrary.find_look_at_rotation(eye, look)
            S['camera'].set_actor_location_and_rotation(eye, rot, False, True)
            unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(eye, rot)
            S['phase'], S['mark'] = 'shoot', S['t']
        elif S['phase'] == 'shoot' and wait > 4:
            S['busy'] = True
            unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + S['name'] + '.png', camera=S['camera'])
            S['busy'] = False
            unreal.log('PARISSTREET picture ' + S['name'])
            S['phase'], S['mark'] = 'aim', S['t']
    except Exception as error:  # noqa: BLE001
        unreal.log_error('PARISSTREET failed %r' % error)
        S['phase'] = 'done'
        unreal.SystemLibrary.quit_editor()
    if S['t'] > 400 and S['phase'] != 'done':
        S['phase'] = 'done'
        unreal.SystemLibrary.quit_editor()


unreal.register_slate_post_tick_callback(tick)

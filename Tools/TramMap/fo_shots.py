"""Offscreen review shots + actor inventory of Ger_FrankfurtOder. Never saves the map.

Run in a throwaway editor (fo_run.sh fo_shots.py) with env FO_SHOT_TAG=<tag> (output Saved/TramMap/shots/<tag>/).
Each shot waits until its PNG exists before the camera moves on (build.py advanced on a tick count, so slow frames
overwrote one view with the next).

Game shots ("g_*"): the RTS camera looks north (+X) and down; the focus point is the ground point at screen centre.
Wide shots ("w_*"): free camera position and look-at, for reading heights and the map edge.
"""
import json
import math
import os
from pathlib import Path

import unreal as u

ROOT = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
MAP = os.environ.get('FO_SHOT_MAP', 'Ger_FrankfurtOder').split('/')[-1]   # bare name: git bash rewrites /Game/... env values
MAP = '/Game/RTS_Survival/Maps/GerMissions/' + MAP
TAG = os.environ.get('FO_SHOT_TAG', 'probe')
OUT = ROOT/'Saved/TramMap/shots'/TAG
OUT.mkdir(parents=True, exist_ok=True)
RES = (1920, 1080)

# focus (x, y), arm length cm, pitch deg (negative = down), yaw deg (0 = north)
GAME = [
    ('g_base', (1500, -31500), 7600, -58, 0),
    ('g_hill_face', (-11000, -22600), 7600, -55, 0),
    ('g_tram_ramp', (-4300, -22000), 7600, -55, 0),
    ('g_depot', (-14500, -14000), 7600, -58, 0),
    ('g_street_south', (-8200, -7000), 7600, -58, 0),
    ('g_markt', (-1500, 2500), 7600, -58, 0),
    ('g_street_mid', (3500, 15000), 7600, -58, 0),
    ('g_forge', (-15000, 23000), 8600, -58, 0),
    ('g_bridgehead', (8500, 29500), 7600, -58, 0),
    ('g_bridge', (9000, 34500), 7600, -58, 0),
    ('g_east_bank', (6000, 39000), 7600, -58, 0),
    ('g_north_town', (13000, 2000), 7600, -58, 0),
    # round 6: junction plates (fo_junctions.py), RTS camera, a little closer
    ('j_forks', (-8100, -15470), 6000, -58, 0),
    ('j_gasse2', (-20, 8720), 5200, -58, 0),
    ('j_bridgehead_e', (9310, 39650), 6000, -58, 0),
    ('j_back_n', (15600, -13490), 5200, -58, 0),
    ('j_damm_cross', (-950, 41410), 5200, -58, 0),
    ('j_north_cross', (25130, -6200), 5200, -58, 0),
    ('j_tram_fork', (8480, 29000), 6000, -58, 0),
    # owner item 7: the game camera at each play edge, looking outward past the boundary (max zoom-out arm)
    ('e_north', (21250, 0), 11000, -50, 0),
    ('e_south', (-21250, -5000), 11000, -50, 180),
    ('e_west', (2000, -40800), 11000, -50, 270),
    ('e_east', (0, 40800), 11000, -50, 90),
    # round 10: one game view per district (owner plan A)
    ('d_schussfeld', (3000, -17500), 8600, -58, 0),
    ('d_altstadt', (4000, -9500), 8600, -58, 0),
    ('d_markt', (3000, 3000), 8600, -58, 0),
    ('d_speicher', (18000, -1500), 8600, -58, 0),
    ('d_kirchviertel', (-8500, 3000), 8600, -58, 0),
    ('d_brueckenkopf', (4000, 22000), 8600, -58, 0),
    ('d_depot', (-16500, -10000), 8600, -58, 0),
]
# name, camera location, look-at
WIDE = [
    ('w_hill_from_town', (-4000, -6000, 5200), (-4000, -26000, 800)),
    ('w_hill_side', (-26000, -19000, 7000), (-6000, -24000, 0)),
    ('w_town_east', (-22000, 4000, 14000), (2000, 24000, 0)),
    ('w_river', (-14000, 26000, 9000), (9000, 34500, 0)),
    ('w_overview', (-1100, 0, 52000), (0, 0, 0)),
    ('w_depot_low', (-9000, -9000, 2600), (-15700, -16800, 300)),
    ('w_bridge_low', (2500, 27500, 2200), (9000, 33800, 0)),
    ('w_forge_low', (-6000, 16500, 3200), (-15000, 23000, 0)),
    ('w_rim_south', (-12000, 0, 9000), (-30000, 0, 0)),
    ('w_east_far', (4000, 24000, 7000), (6000, 46000, 0)),
]


def jobs():
    out = []
    for name, (fx, fy), arm, pitch, yaw in GAME:
        p, w = math.radians(-pitch), math.radians(yaw)
        cam = (fx - arm*math.cos(p)*math.cos(w), fy - arm*math.cos(p)*math.sin(w), arm*math.sin(p))
        out.append((name, cam, (fx, fy, 0)))
    out += WIDE
    if os.environ.get('FO_SHOT_REF'):
        out = [('ref_%d' % k, (x - 5000, y, 6600), (x, y, 0)) for k, (x, y) in enumerate(json.loads(os.environ['FO_SHOT_REF']))]
    if os.environ.get('FO_SHOT_CUSTOM'):   # [[name, [cx, cy, cz], [lx, ly, lz]], ...] e.g. Ger_Berlin reference views
        extra = [(n, tuple(c), tuple(l)) for n, c, l in json.loads(os.environ['FO_SHOT_CUSTOM'])]
        out = out + extra if os.environ.get('FO_SHOT_ONLY') else extra      # with FO_SHOT_ONLY: name them there too
    only = os.environ.get('FO_SHOT_ONLY')
    if only:
        keep = set(only.split(','))
        out = [j for j in out if j[0] in keep]
    return out


def inventory(editor):
    actors = u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors()
    rows = []
    for a in actors:
        loc = a.get_actor_location()
        rows.append([a.get_actor_label(), a.get_class().get_name(), str(a.get_folder_path()),
                     round(loc.x), round(loc.y), round(loc.z)])
    (OUT/'inventory.json').write_text(json.dumps(rows, indent=0))
    u.log_warning('FO_SHOTS inventory %d actors' % len(rows))


u.EditorLoadingAndSavingUtils.load_map(MAP)
editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
u.log_warning('FO_SHOTS world %s' % editor.get_editor_world().get_path_name())
assert os.environ.get('FO_SHOT_MAP') or editor.get_editor_world().get_path_name().split('.')[0] == MAP
if os.environ.get('FO_INVENTORY'):
    inventory(editor)
JOBS = jobs()
camera = u.get_editor_subsystem(u.EditorActorSubsystem).spawn_actor_from_class(u.CameraActor, u.Vector(0, 0, 6000))
camera.camera_component.set_editor_property('field_of_view', 55.0)
state = dict(i=0, n=0, wait=0)


def tick(dt):
    try:
        if state['i'] >= len(JOBS):
            u.unregister_slate_post_tick_callback(state['handle'])
            u.log_warning('FO_SHOTS done %d' % len(JOBS))
            u.EditorPythonScripting.set_keep_python_script_alive(False)
            u.SystemLibrary.quit_editor()
            return
        name, src, dst = JOBS[state['i']]
        target = OUT/(name+'.png')
        if state['n'] == 0:
            if target.exists():
                target.unlink()
            pos = u.Vector(*src)
            rot = u.MathLibrary.find_look_at_rotation(pos, u.Vector(*dst))
            camera.set_actor_location_and_rotation(pos, rot, False, False)
            editor.set_level_viewport_camera_info(pos, rot)
        if state['n'] == 30:
            u.AutomationLibrary.finish_loading_before_screenshot()
        if state['n'] == 70:
            u.AutomationLibrary.take_high_res_screenshot(RES[0], RES[1], str(target), camera)
        state['n'] += 1
        if state['n'] > 72 and (target.exists() or state['n'] > 900):
            if not target.exists():
                u.log_warning('FO_SHOTS missing %s' % name)
            state.update(i=state['i']+1, n=0)
    except Exception:
        u.unregister_slate_post_tick_callback(state['handle'])
        u.EditorPythonScripting.set_keep_python_script_alive(False)
        raise


u.EditorPythonScripting.set_keep_python_script_alive(True)
state['handle'] = u.register_slate_post_tick_callback(tick)

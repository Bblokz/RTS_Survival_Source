SHOT_TAG = 'r7'
SHOT_ONLY = ['rts_pads34', 'rts_yard', 'rts_row']
"""Fixed camera pictures of the Berlin air patrol field (editor viewport, exec through berlin_editor_server).
SHOT_TAG names the sub folder of Saved/BerlinAirfield/shots. Views: top-down over the field, the RTS look (camera east
of the target looking west, 62 deg down) from two heights, and a low oblique per pad pair."""
import math
import os

import unreal

SHOT_TAG = globals().get('SHOT_TAG', 'r0')
OUT = 'D:/UE5Projects/RTS_Survival/Saved/BerlinAirfield/shots/%s/' % SHOT_TAG
os.makedirs(OUT, exist_ok=True)
CX, CY = -20212.0, 16700.0
# name, target x, y, height above ground, pitch (deg down), yaw (deg; -90 = looking west from the east)
VIEWS = [
    ('top', CX, CY, 9000.0, 89.0, 0.0),
    ('rts_high', CX, CY, 6500.0, 62.0, -90.0),
    # Round 5: the whole row (centre along 3000) and the supply yard past pad 1.
    ('rts_row', -19404.0, 19015.0, 7500.0, 62.0, -90.0),
    ('rts_yard', -21344.0, 24514.0, 4200.0, 62.0, -90.0),
    ('rts_pads34', -17800.0, 14600.0, 4200.0, 62.0, -90.0),
    ('rts_pads12', -21600.0, 18800.0, 4200.0, 62.0, -90.0),
    ('low_south', -16000.0, 16700.0, 1800.0, 30.0, 180.0),
    ('low_east', CX, 21500.0, 2000.0, 32.0, -90.0),
    ('close_pad3', -18600.0, 16000.0, 1300.0, 45.0, -90.0),
    ('close_pad2', -19847.0, 19200.0, 1300.0, 45.0, -90.0),
]
SHOT_ONLY = globals().get('SHOT_ONLY')
JOBS = [v for v in VIEWS if not SHOT_ONLY or v[0] in SHOT_ONLY]
_ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
_w = _ues.get_editor_world()
_s = {'i': 0, 'n': 0}


def _z(x, y):
    hits = unreal.SystemLibrary.line_trace_multi(_w, unreal.Vector(x, y, 30000), unreal.Vector(x, y, -30000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    for hit in hits or []:
        t = hit.to_tuple()
        if t[9] and 'Landscape' in t[9].get_class().get_name():
            return t[4].z
    return 0.0


def _defer():
    if _s['i'] >= len(JOBS):
        print('shots', len(JOBS), OUT)
        return True
    name, x, y, h, pitch, yaw = JOBS[_s['i']]
    if _s['n'] == 0:
        back = h / math.tan(math.radians(pitch))
        r = math.radians(yaw)
        cam = unreal.Vector(x - back * math.cos(r), y - back * math.sin(r), _z(x, y) + h)
        _ues.set_level_viewport_camera_info(cam, unreal.Rotator(roll=0.0, pitch=-pitch, yaw=yaw))
    if _s['n'] == 70:
        unreal.AutomationLibrary.finish_loading_before_screenshot()
    if _s['n'] == 100:
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + name + '.png')
    _s['n'] += 1
    if _s['n'] > 125:
        _s['n'] = 0
        _s['i'] += 1
    return False

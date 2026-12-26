"""Cameras of landmarks_gpu_pictures.sh in the running game (clouds, usual light), as the player's camera stands: 58 degrees down.
views: camera string;   count: number of views before the damage;   sheet: pictures to Saved/Warsaw/landmarks/map/ with their brightness"""
import json
import math
import os
import sys

R = 'D:/UE5Projects/RTS_Survival/Saved/'
AT = {a['label'][8:]: a['at'] for a in json.load(open(R + 'Warsaw/landmarks/placement.json'))['actors']}
WIDE, USUAL, LOW = 52, 30, 15
_n = lambda k, dx=0, dy=0: (AT[k][0] + dx, AT[k][1] + dy)
VIEWS = {  # name: (point looked at, arm in m, yaw); the first four are the cameras of livingcity/map_views.py, for before and after (arm 52)
    '06_theatre': ((5200, -17200), 0, -90), '14_castle': ((-1500, -12200), 0, -90), '08_saxon': ((-400, -28500), 0, -90), '10_central': ((-17600, -24000), 0, -90),
    'theatre_usual': (_n('GrandTheatre'), USUAL, -90), 'theatre_front': (_n('GrandTheatre', -600), USUAL, 0), 'theatre_wide': (_n('GrandTheatre'), WIDE, -90),
    'theatre_close': (_n('GrandTheatre', -900, 300), LOW, 0),
    'castle_usual': (_n('RoyalCastle'), USUAL, -90), 'castle_wide': (_n('RoyalCastle'), WIDE, -90),
    'prudential_usual': (_n('Prudential'), USUAL, -90), 'prudential_wide': (_n('Prudential'), WIDE, -90),
    'station_usual': (_n('CentralStation', 0, 1200), USUAL, -90), 'station_wide': (_n('CentralStation'), WIDE, -90), 'station_letters': (_n('CentralStation', 0, 3700), 22, -90),
    'colonnade_usual': (_n('SaxonColonnade'), USUAL, -90), 'fountain_usual': (_n('SaxonFountain'), USUAL, -90), 'garden_wide': ((-2300, -24000), WIDE, -90),
    'column_usual': (_n('SigismundColumn'), USUAL, -90), 'column_wide': (_n('SigismundColumn'), WIDE, -90)}
CLEAN = len(VIEWS)
VIEWS.update({'after_theatre': VIEWS['theatre_front'], 'after_castle': VIEWS['castle_usual'], 'after_prudential': VIEWS['prudential_usual'], 'after_station': VIEWS['station_usual']})


def camera(name):
    (x, y), arm, yaw = VIEWS[name]
    up = arm * 100 * math.sin(math.radians(58)) if arm else 4410
    back, a = up / math.tan(math.radians(58)), math.radians(yaw)
    return '%d,%d,%d,-58,%d' % (x - back * math.cos(a), y - back * math.sin(a), 1200 + up, yaw)


names = list(VIEWS)
if sys.argv[1] == 'views':
    print(';'.join(camera(n) for n in names))
elif sys.argv[1] == 'count':
    print(CLEAN)
else:
    import numpy as np
    from PIL import Image
    os.makedirs(R + 'Warsaw/landmarks/map', exist_ok=True)
    for i, n in enumerate(names):
        f = R + 'PerfAudit/Shots/WAR_LMK_view%d_var1.png' % i
        if not os.path.exists(f):
            print('missing', n)
            continue
        im = Image.open(f).convert('RGB')
        im.save(R + 'Warsaw/landmarks/map/%s.png' % n)
        g = np.asarray(im.convert('L'))
        print('%-18s mean %3d  p95 %3d  p99 %3d' % (n, g.mean(), np.percentile(g, 95), np.percentile(g, 99)))

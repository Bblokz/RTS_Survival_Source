"""Pictures of the package on Ger_Velbert under the map's own night light; the map is changed in memory only. Request for terrain/run_editor.sh (kind gpu)."""
import math
import sys

for p in ('bridges', 'terrain'):
    p = 'D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/' + p
    if p not in sys.path:
        sys.path.insert(0, p)
import unreal

import brg_plan as plan
import make_placement
import vel_common as pc
import vel_pics

OUT = 'V:/RR_Velbert/bridges/ue1/'
pc.load_layout()
pc.open_map()
print('stand-ins out', pc.clear_prefix('STAND_bridges_'), 'mine out', pc.clear_prefix('VEL_BRG_'))
rows = {r['label'][8:]: r for r in make_placement.rows()}
made = {}
for n, r in rows.items():
    made[n] = pc.spawn(unreal.load_class(None, r['class']), *r['at'], yaw=r['yaw'], label=r['label'])
hb2 = made['BrokenBridge']
state = lambda v: (lambda: hb2.call_method('SetVelbertState', (v, True)))
jobs = []


def shot(name, at, arm=4200.0, pitch=55, yaw=0, before=None):
    pos, p, y = vel_pics.orbit(at[0], at[1], at[2], arm, pitch, yaw)
    jobs.append((OUT + name + '.png', pos, p, y, before))


for n in ('HighBridge', 'NorthBridge1', 'NorthBridge2', 'Footbridge1', 'Footbridge2'):
    shot(n, rows[n]['at'])
shot('HighBridge_near', rows['HighBridge']['at'], 2200, 45)
shot('NorthBridge1_near', rows['NorthBridge1']['at'], 2200, 45)
shot('BrokenBridge_0', rows['BrokenBridge']['at'], before=state(0))
shot('BrokenBridge_0_near', rows['BrokenBridge']['at'], 2200, 45)
shot('BrokenBridge_1', rows['BrokenBridge']['at'], before=state(1))
for i in plan.STAIRS:
    a = plan.at(i, 0)
    shot('Stair%s' % i[1], (a[0], a[1], 450), 3200)
for i in ('r1', 'r2', 'r4'):
    a = plan.at(i, 0)
    shot('Ramp%s' % i[1], (a[0], a[1], 450), 4200)
for n in ('Weir', 'Culvert1', 'Revetment03', 'Revetment04'):
    shot(n, (*rows[n]['at'][:2], -500), 2600)
# other headings: a face that is wound the wrong way shows as a hole
for n, y in (('HighBridge', 180), ('BrokenBridge', 180), ('BrokenBridge', 90), ('NorthBridge1', 180), ('NorthBridge2', 180), ('Culvert2', 90), ('Culvert3', 180), ('Weir', 180)):
    low = n[:4] in ('Culv', 'Weir')
    shot('%s_yaw%d' % (n, y), (*rows[n]['at'][:2], -500 if low else 0), 2600 if low else 4200, yaw=y, before=state(0) if n == 'BrokenBridge' else None)
for i in ('r3', 'r5'):
    a = plan.at(i, 0)
    shot('Ramp%s' % i[1], (a[0], a[1], 450), 4200)
    shot('Ramp%s_yaw180' % i[1], (a[0], a[1], 450), 4200, yaw=180)
_defer = vel_pics.start(jobs)

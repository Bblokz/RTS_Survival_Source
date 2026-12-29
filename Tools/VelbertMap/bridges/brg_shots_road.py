"""Pictures of the new road on an own COPY of Ger_Velbert (made and deleted by pics_road.sh): the placed bridges get the deck meshes of the trial folder, in memory only. Request for velbert_editor_server.py (kind gpu).
BRG_LIVE=1: the meshes as installed, nothing swapped. BRG_ENDS=1: only the eight road ends, 45 m and one near picture; =2: five of them."""
import os
import sys

for p in ('bridges', 'terrain'):
    p = 'D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/' + p
    if p not in sys.path:
        sys.path.insert(0, p)
import unreal

import brg_plan as plan
import vel_pics

OUT = os.environ.get('BRG_OUT', 'V:/RR_Velbert/bridges/ue3/')
COPY = '/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Bridges_Scratch'
TRIAL = '/Game/RTS_Survival/Blueprints/Environment/Velbert/BridgesTrial/Meshes/'
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(COPY)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
assert 'Bridges_Scratch' in world.get_path_name(), world.get_path_name()
made = {a.get_actor_label()[8:]: a for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors() if a.get_actor_label().startswith('VEL_BRG_')}
print('placed', len(made))


def swap():
    if os.environ.get('BRG_LIVE'):
        return
    n = 0
    for a in made.values():
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            m = c.get_editor_property('static_mesh')
            t = m and unreal.load_asset(TRIAL + m.get_name()) if m and m.get_name().endswith('_Deck') and 'Footbridge' not in m.get_name() else None
            if t:
                c.set_static_mesh(t)
                n += 1
    unreal.log_warning('VELB swapped %d decks' % n)


state = lambda v: (lambda: made['BrokenBridge'].call_method('SetVelbertState', (v, True)))
jobs = []


def shot(name, at, arm=5200.0, pitch=55, yaw=0, before=None):
    pos, p, y = vel_pics.orbit(at[0], at[1], at[2], arm, pitch, yaw)
    jobs.append((OUT + name + '.png', pos, p, y, before))


L = {i: plan.frame(i)[2] / 2 for i in ('hb1', 'hb2', 'nb1', 'nb2', 'f1', 'f2')}
end = lambda i, e, d=1.0: (*plan.at(i, e * (L[i] - d), 0)[:2], 0)
if not os.environ.get('BRG_LIVE'):
    shot('old_hb1_w25', end('hb1', -1), 3100)
    shot('old_nb1_w45', end('nb1', -1, 6), 5500)
first = swap
for n, i in (('1_hb1', 'hb1'), ('2_hb2_0', 'hb2'), ('3_hb2_1', 'hb2'), ('4_nb1', 'nb1'), ('5_nb2', 'nb2'), ('6_f1', 'f1'), ('7_f2', 'f2')):
    b = first if n == '1_hb1' else state(0) if n == '2_hb2_0' else state(1) if n == '3_hb2_1' else None
    shot(n, (*plan.at(i, 0)[:2], 0), 5700, before=b)
for i in ('hb1', 'hb2', 'nb1', 'nb2'):
    for e, w in ((-1, 'w'), (1, 'e')):
        shot('%s_%s25' % (i, w), end(i, e), 3100)
shot('hb1_w45', end('hb1', -1, 6), 5500)
shot('nb1_w45', end('nb1', -1, 6), 5500)
shot('nb2_near', end('nb2', -1, 0.5), 1500, 50)
for i, e in (('f1', -1), ('f2', 1)):
    shot('%s_end' % i, end(i, e, 5), 3100)
for n in ('Revetment03', 'Revetment05', 'Revetment09', 'Revetment10', 'Revetment12'):
    p = made[n].get_actor_location()
    for y in (0, 180):
        shot('%s_yaw%d' % (n, y), (p.x, p.y, -500), 2600, yaw=y)
if os.environ.get('BRG_ENDS'):
    jobs = [j for j in jobs if j[0].endswith(('_w25.png', '_e25.png', '_w45.png', 'nb2_near.png')) and '/old_' not in j[0]]
    if os.environ['BRG_ENDS'] == '2':
        jobs = jobs[-3:] + [j for j in jobs if j[0].endswith(('nb1_w25.png', 'hb1_e25.png'))]
    swap()
_defer = vel_pics.start(jobs)

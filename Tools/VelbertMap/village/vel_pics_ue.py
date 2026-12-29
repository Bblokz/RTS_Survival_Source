"""Pictures of the village on a scratch copy of Ger_Velbert (vel_pics.sh makes and deletes it): the placed actors are put in from placement.json in memory only, nothing is saved.
Throwaway editor with the graphics card (vel_pics.sh). Env SHOTS = names to take. -> V:/RR_Velbert/village/ue/<name>.png"""
import json
import os
import sys
import traceback

import unreal

sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain']
import vel_pics  # noqa: E402

OUT = 'V:/RR_Velbert/village/ue/'
P = json.load(open('V:/RR_Velbert/village/placement.json'))['actors']
R8 = os.environ.get('R8')                                                             # round 8 before the window: the live lists; the changed pieces stand twice (live, trial) and are switched, so both pictures show the same map
CHANGED = ('CampTent_A', 'CampTent_B', 'CampTent_C', 'CampTent_D', 'CampFuel', 'CampStores', 'CampDugout', 'CampWash', 'HayWaggon', 'LineRepair', 'Signpost_Camp', 'Tall_GableBarn')
CAMPS = 'V:/RR_Velbert/camps/%splacement.json' % ('' if os.path.exists('V:/RR_Velbert/camps/placement.json') else 'draft_')
LEAVE = ('Boulder_a_3106', 'FieldWall_c_3107', 'Boulder_b_3108', 'Boulder_a_3110', 'Boulder_d_0908')          # stones of heath that terrain leaves out from round 6 on
BP = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Village/Blueprints/BP_VEL_%s'
S = dict(t=0, defer=None, done=False)
SUB = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
STOOD, FALLEN = [], []
OLD, NEW = [], []
MAP = '/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Village_Scratch'          # our own copy: the real map stays free for terrain


def say(m):
    unreal.log_warning('VEL_VIL_PIC ' + m)


def cls_of(a, trial=False):
    path = a['class'].split('.')[0]
    if trial:
        path = path.replace('/Village/Blueprints/', '/Village/TrialR8/Blueprints/')
    return unreal.EditorAssetLibrary.load_blueprint_class(path)


def spawn(cls, at, yaw, scale=1.0):
    a = SUB.spawn_actor_from_class(cls, unreal.Vector(*at), unreal.Rotator(0, 0, yaw))
    a.set_actor_scale3d(unreal.Vector(scale, scale, scale))
    return a


def fell():
    """The houses of the west, the hamlet and the farm as they lie after the fall."""
    for a in STOOD:
        a.set_is_temporarily_hidden_in_editor(True)
    for a in FALLEN:
        a.set_is_temporarily_hidden_in_editor(False)


def twin(a, act):
    if R8 and a['class'].split('.')[0].endswith(CHANGED):
        b = spawn(cls_of(a, True), a['at'], a['yaw'], a['scale'])
        b.set_is_temporarily_hidden_in_editor(True)
        OLD.append(act)
        NEW.append(b)


def show(new):
    for a in OLD:
        a.set_is_temporarily_hidden_in_editor(new)
    for a in NEW:
        a.set_is_temporarily_hidden_in_editor(not new)


def build():
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(MAP)
    if not unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world().get_path_name().startswith(MAP):
        raise RuntimeError('the scratch map did not open')
    old = [a for a in SUB.get_all_level_actors() if a.get_actor_label().startswith(('STAND_village', 'VEL_VIL_', 'VEL_CAMP_')) or a.get_actor_label().endswith(LEAVE)]
    for a in old:
        SUB.destroy_actor(a)
    z = {}
    for a in P:
        key = a['label'][8:-3]
        act = spawn(cls_of(a), a['at'], a['yaw'], a['scale'])
        z[key] = a['at']
        twin(a, act)
        if key in ('Slate_A', 'Frame_A', 'Farm_A', 'Barn_B', 'Inn_A'):
            STOOD.append(act)
            r = spawn(unreal.EditorAssetLibrary.load_blueprint_class(BP % ('Remnant_' + key.split('_')[0])), a['at'], a['yaw'])
            r.set_is_temporarily_hidden_in_editor(True)
            FALLEN.append(r)
    camps = json.load(open(CAMPS))['actors']
    extra = 'V:/RR_Velbert/village/camp/ground_for_pics.json'                    # the ground group, as long as it is not in the list of the camps
    if os.path.exists(extra) and not any(q.get('group') == 'ground' for q in camps):
        camps += json.load(open(extra))
    for a in camps:
        twin(a, spawn(cls_of(a), a['at'], a['yaw'], a['scale']))
    z.update({k: a['at'] for a in reversed(camps) for k in CHANGED if a['class'].split('.')[0].endswith(k)})
    say('%d actors of the camps' % len(camps))
    say('%d stand-ins out, %d actors in' % (len(old), len(P)))
    at = lambda key, dz=100: (z[key][0], z[key][1], z[key][2] + dz)  # noqa: E731
    views = [('west', at('Inn_A'), 4400, 52), ('hamlet', (-12700, -18300, 60), 4200, 52), ('meadow', (-20000, -8700, 60), 5000, 52), ('farm', (-2600, 27100, 60), 4800, 52), ('farm_south', (-7600, 27500, 60), 3800, 52),
             ('north', at('Frame_B'), 3600, 52), ('mast', at('Mast_Stump', 700), 5200, 45), ('mast_far', (1500, -31500, 0), 5200, 40), ('poles', at('Wires_West', 100), 4200, 50),
             ('near_inn', at('Inn_A', 250), 1700, 42), ('near_well', at('Well_A'), 1400, 45), ('near_shed', at('CartShed'), 1700, 45), ('near_wall', (-20000, -11350, 100), 1700, 45), ('near_kotten', at('Kotten_A', 200), 1600, 42)]
    views += [('p_shrine', at('Shrine'), 2600, 50), ('p_start', (-20984, -29600, 0), 3046, 70), ('p_cart', at('StoveCart'), 1500, 55), ('p_kiln', at('Kiln', 200), 3400, 52), ('p_waggon', at('HayWaggon'), 2800, 52), ('p_haybarn', at('HayBarn', 200), 3000, 52), ('p_trough', at('Trough'), 2800, 52),
              ('p_lorry', at('BurntLorry'), 2800, 52), ('p_pit', at('HeadFrame', 500), 5200, 50), ('p_hut', at('ShepherdHut'), 2800, 52), ('p_line', at('LineRepair'), 3400, 52), ('p_timber', at('SawPlace'), 3200, 52), ('p_load', (-11150, 18200, 60), 3000, 52), ('p_orchard', (24650, 16600, 60), 3600, 52), ('p_farm', (-2900, 27700, 60), 4600, 52)]
    views += [('c_start_usual', (-21000, -29600, 0), 3000, 58), ('c_first', (-20984, -29600, 0), 3046, 70), ('c_form_camp', (-21000, -29600, 0), 5200, 58), ('c_fob', (-16800, 12000, 0), 5200, 58),      # terrain's own views
              ('c_tents', (-18700, -32300, 80), 2300, 52), ('c_fuel', (-20700, -32060, 80), 1700, 50), ('c_dugout', (-19000, -25900, 80), 2200, 52), ('c_yard', (-13100, 11000, 100), 3600, 50), ('c_wall', (-15700, 15700, 60), 2400, 50),
              ('c_cliff', (-8921, -17639, 1200), 3000, 58)]                                      # the cliff nearest to the start: the tents must be darker than its caps
    views += [('r7_first', (-20184, -31200, 0), 3046, 70), ('r7_group', (-18950, -32250, 80), 1700, 52), ('r7_hollow', (-25300, -22200, 0), 5200, 58), ('r7_hill', (5000, -13900, 900), 5200, 58), ('r7_road', (-10900, -25600, 0), 5200, 58),
              ('r7_heath', (27000, -8900, 0), 5200, 58), ('r7_north', (18900, 6000, 0), 5200, 58), ('r7_hamlet', (-12900, -18100, 0), 3000, 58), ('r7_inn', (-11000, -33300, 0), 3600, 58)]
    want = [q for q in os.environ.get('SHOTS', '').split('+') if q]
    jobs = [(OUT + n + '.png',) + vel_pics.orbit(*p, arm, pitch, 0) for n, p, arm, pitch in views if not want or n in want]
    jobs += [(OUT + n + '.png',) + vel_pics.orbit(*p, arm, pitch, 0) + (fell,) for n, p, arm, pitch in (('heap_hamlet', (-12300, -18100, 60), 4200, 52), ('heap_farm', (-2000, 27400, 60), 4200, 52), ('heap_near', at('Frame_A'), 2400, 48))
             if not want or n in want]
    if R8:
        near = [('first', (-20184, -31200, 0), 3046, 70), ('group', (-18950, -32250, 80), 1700, 52), ('stores', at('CampStores', 60), 1300, 52), ('dugout', at('CampDugout', 80), 1700, 52), ('heath', (27000, -8900, 0), 5200, 58), ('barn', at('Tall_GableBarn', 300), 2800, 52), ('waggon', at('HayWaggon'), 1700, 52)]
        jobs = [(OUT + pre + n + '.png',) + vel_pics.orbit(*p, arm, pitch, 0) + (lambda new=new: show(new),) for new, pre in ((False, 'r8_before_'), (True, 'r8_after_')) for n, p, arm, pitch in near]
        say('%d pieces stand twice' % len(NEW))
    say('%d pictures' % len(jobs))
    S['defer'] = vel_pics.start(jobs)


def tick(delta):
    S['t'] += delta
    if S['done'] or S.get('busy'):
        return
    S['busy'] = True
    try:
        if S['defer'] is None and S['t'] > 12:
            build()
        elif S['defer'] is not None and S['defer']():
            S['done'] = True
            say('finished')
            unreal.SystemLibrary.quit_editor()
    except Exception:  # noqa: BLE001
        say('ERROR ' + traceback.format_exc()[-900:])
        S['done'] = True
        unreal.SystemLibrary.quit_editor()
    finally:
        S['busy'] = False


unreal.register_slate_post_tick_callback(tick)

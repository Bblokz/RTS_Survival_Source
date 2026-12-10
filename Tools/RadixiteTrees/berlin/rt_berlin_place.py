# Seat and spawn the Radixite trees from Saved/RadixiteTrees/berlin/plan.json in the throwaway Ger_Berlin editor
# (rt_editor.sh, sent with rt_cmd.py). Labels RADTREE_<area>_<n>_<key>, outliner folder Berlin/RadixiteTrees.
# Rerunnable: old RADTREE_* actors are destroyed first. Each slot takes the first candidate whose downward trace hits
# the landscape (not a ruin, rubble heap, prop or crater dish), with a ground normal within 18 deg of up, no blocking
# actor within 4.5 m and a Character navmesh point within 1.5 m (open ground). Does NOT save (rt_berlin_save.py does).
import json
import math

import unreal

PLAN = 'D:/UE5Projects/RTS_Survival/Saved/RadixiteTrees/berlin/plan.json'
REPORT = 'D:/UE5Projects/RTS_Survival/Saved/RadixiteTrees/berlin/place_report.json'
HOME = '/Game/RTS_Survival/Blueprints/Environment/RadixiteTrees/'
FOLDER = 'Berlin/RadixiteTrees'
CLEAR_R = 450.0
MIN_NZ = math.cos(math.radians(18))

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
plan = json.load(open(PLAN))
print('map', world.get_path_name())

for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
    if a.get_actor_label().startswith('RADTREE_'):
        eas.destroy_actor(a)


def seat(x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 30000), unreal.Vector(x, y, -30000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
    if not hit:
        return None, 'no hit'
    t = hit.to_tuple()
    comp = t[9] if len(t) > 9 else None
    if comp is None or 'Landscape' not in comp.get_class().get_name():
        return None, 'hit %s' % (t[8].get_actor_label() if len(t) > 8 and t[8] else comp)
    if t[6].z < MIN_NZ:
        return None, 'slope nz %.2f' % t[6].z
    return t[4], 'ok'


def blockers(p):
    types = [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY2]    # WorldStatic, WorldDynamic
    found = unreal.SystemLibrary.sphere_overlap_actors(world, p + unreal.Vector(0, 0, 200), CLEAR_R, types, unreal.Actor, [])
    if isinstance(found, tuple):
        found = found[-1]
    out = []
    for a in found or []:
        cls = a.get_class().get_name()
        if 'Landscape' in cls or a.get_actor_label().startswith(('FOL_Gift_', 'RADTREE_', 'BERW_')):  # BERW_ water planes reach under the banks; the trace already proved bare landscape
            continue
        if cls in ('NavMeshBoundsVolume', 'PostProcessVolume', 'LightmassImportanceVolume', 'TriggerBox', 'TriggerSphere'):
            continue
        out.append('%s(%s)' % (a.get_actor_label(), cls))
    return out


def on_nav(p):
    try:
        q = unreal.NavigationSystemV1.project_point_to_navigation(world, p, None, None, unreal.Vector(150, 150, 300))
    except Exception as e:  # noqa: BLE001
        return 'err %r' % e
    if q is None:
        return False
    return (q - p).length() < 160


report = dict(placed=[], rejected={})
counts = {}
for s in plan['slots']:
    cls = unreal.load_class(None, '%sBP_RadTree_%s.BP_RadTree_%s_C' % (HOME, s['key'], s['key']))
    done = False
    for i, (x, y) in enumerate(s['candidates']):
        p, why = seat(x, y)
        tag = '%s_%s_%d' % (s['area'], s['key'], i)
        if p is None:
            report['rejected'][tag] = why
            continue
        b = blockers(p)
        if b:
            report['rejected'][tag] = 'blocked ' + ', '.join(b[:4])
            continue
        nv = on_nav(p)
        if nv is False:
            report['rejected'][tag] = 'off navmesh'
            continue
        a = eas.spawn_actor_from_class(cls, unreal.Vector(p.x, p.y, p.z - 5.0), unreal.Rotator(0, 0, s['yaw']))
        n = counts[s['area']] = counts.get(s['area'], 0) + 1
        a.set_actor_label('RADTREE_%s_%d_%s' % (s['area'], n, s['key']))
        a.set_folder_path(FOLDER)
        report['placed'].append(dict(label=a.get_actor_label(), x=round(p.x), y=round(p.y), z=round(p.z), yaw=s['yaw'], candidate=i, nav=str(nv)))
        done = True
        break
    if not done:
        report['rejected'][s['area'] + '_' + s['key']] = 'NO CANDIDATE LEFT'
json.dump(report, open(REPORT, 'w'), indent=1)
print('placed', len(report['placed']), 'of', len(plan['slots']))
for r in report['placed']:
    print('  ', r)
print('rejected', json.dumps(report['rejected'], indent=0)[:3000])

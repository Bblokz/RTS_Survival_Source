"""Which ruins on Ger_Berlin have room for their larger, climbable version. Only READS the map: never saves anything.

    sh Source/Tools/BerlinMap/ruinkit/run_climbable_swap_list.sh     (DebugGame commandlet)

For every ruin a climbable one is made from: the ground under the new floors and at the foot of the stairs (landscape height against
the foot of the ruin) and what stands in the way there.Result: swap_list.json
in Saved/Berlin/climb. The owner swaps the actors himself (right click, Replace Selected Actors With)."""
import collections
import json
import math

import unreal

MAP = '/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin'
TABLE = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinRuinKit/Model/Climbable/climbable.json'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/Berlin/climb/swap_list.json'
MADE_FROM = {'B2_Facade2St_A': 'C1', 'B2_Facade2St_B': 'C2', 'B3_Facade4St': 'C3', 'B4_Firewall': 'C4', 'B5_CornerL': 'C5',
             'E7_HalfHouse_A': 'C6', 'E7_HalfHouse_B': 'C6'}
STEP = 90.0
FOOT_SLACK = 35.0          # the stairs reach this far into the ground, and a soldier steps this high
GROUND_SLACK = 90.0
KINDS = [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY2, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY6]


def ground(world, x, y, z):
    hits = unreal.SystemLibrary.line_trace_multi_for_objects(world, unreal.Vector(x, y, z + 3000), unreal.Vector(x, y, z - 1500), KINDS[:1], False,
                                                             [], unreal.DrawDebugTrace.NONE, True)
    for hit in hits or []:
        row = hit.to_tuple()
        actor = row[9]
        if actor and isinstance(actor, unreal.LandscapeProxy):
            return row[4].z
    return None


def look_at(world, actor, row):
    place = actor.get_actor_transform()
    foot = actor.get_actor_location()

    def at(lx, ly, lz=0.0):
        return place.transform_location(unreal.Vector(lx, ly, lz))
    stand = row['zones'][0]['stand']
    base, heights, foreign = foot.z, [], collections.Counter()
    # the open end of the first flight: where it is lowest, on the side of the yard
    walk = [z for z in row['zones'] if z['name'] == 'F1'][0]['stand']
    along_x = (stand[1][0] - stand[0][0]) > (stand[1][1] - stand[0][1])
    centre = [(stand[0][i] + stand[1][i]) / 2 for i in (0, 1)]
    ends = [(stand[0][0], centre[1]), (stand[1][0], centre[1])] if along_x else [(centre[0], stand[0][1]), (centre[0], stand[1][1])]
    middle = [(walk[0][i] + walk[1][i]) / 2 for i in (0, 1)]
    low = max(ends, key=lambda e: math.hypot(e[0] - middle[0], e[1] - middle[1]))
    out = [low[0] - centre[0], low[1] - centre[1]]
    size = math.hypot(*out)
    entry = (low[0] + out[0] / size * 60, low[1] + out[1] / size * 60)
    p = at(*entry)
    entry_z = ground(world, p.x, p.y, base)
    for box in row['interior'] + [stand]:
        x = box[0][0] + 45
        while x < min(box[1][0], 1e9):
            y = box[0][1] + 45
            while y < box[1][1]:
                q = at(x, y)
                z = ground(world, q.x, q.y, base)
                if z is not None:
                    heights.append(z - base)
                for lift in (90, 230, 420):
                    found = unreal.SystemLibrary.sphere_overlap_actors(world, at(x, y, lift), 45.0, KINDS, None, [actor])
                    for other in found or []:
                        if not isinstance(other, unreal.LandscapeProxy) and not isinstance(other, unreal.Volume):
                            foreign[other.get_actor_label() + ' (' + other.get_class().get_name() + ')'] += 1
                y += STEP
            x += STEP
    return dict(entry=None if entry_z is None else round(entry_z - base), low=round(min(heights)) if heights else None,
                high=round(max(heights)) if heights else None, foreign=foreign.most_common(6), touched=sum(foreign.values()))


def verdict(info):
    if info['entry'] is None or info['high'] is None:
        return 'no ground found'
    if abs(info['entry']) > FOOT_SLACK:
        return 'stairs would end %+d cm off the ground' % -info['entry']
    if info['high'] > GROUND_SLACK or info['low'] < -GROUND_SLACK:
        return 'ground too uneven (%d..%d cm)' % (info['low'], info['high'])
    if info['touched'] == 0:
        return 'free'
    return 'clear first' if info['touched'] <= 25 else 'taken'


def run():
    rows = json.load(open(TABLE))
    unreal.EditorLoadingAndSavingUtils.load_map(MAP)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    out = []
    for actor in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        name = actor.get_class().get_name()
        source = name[len('BP_BerlinRuin_'):-2] if name.startswith('BP_BerlinRuin_') else None
        if source not in MADE_FROM:
            continue
        cid = MADE_FROM[source]
        info = look_at(world, actor, rows[cid])
        loc = actor.get_actor_location()
        info.update(label=actor.get_actor_label(), source=source, to=rows[cid]['piece'], x=round(loc.x), y=round(loc.y), z=round(loc.z),
                    yaw=round(actor.get_actor_rotation().yaw, 1), scale=round(actor.get_actor_scale3d().x, 2))
        info['verdict'] = verdict(info)
        out.append(info)
    json.dump(out, open(OUT, 'w'), indent=1)
    unreal.log_warning('CLIMB_SWAP %d ruins looked at' % len(out))
    for key, count in collections.Counter((r['to'], r['verdict'].split(' ')[0]) for r in out).most_common():
        unreal.log_warning('CLIMB_SWAP %s %d' % (key, count))


run()

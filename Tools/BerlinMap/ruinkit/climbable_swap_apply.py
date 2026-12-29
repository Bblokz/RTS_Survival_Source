"""Swaps chosen Berlin ruins for their climbable version, the same ones on Ger_Berlin and Coop_Berlin.

    sh Source/Tools/BerlinMap/ruinkit/run_climbable_swap_apply.sh <sp|coop> <trial|real>      (back up the maps first)

Two stages, because an editor without graphics cannot place actors (it asks the viewport under the mouse and divides by zero), and a
commandlet does not put placed actors into the navigation: the stairs would be missing from the saved navmesh.
place   commandlet: the new actor on the spot, folder and tags of the old one, which goes; saves CLIMB_TARGET.
finish  editor without graphics: opens CLIMB_TARGET, waits for the navmesh, builds it once more, checks lanes, ways up, sound links and
        the co-op gate, and saves only when all is well (a map saved during the navigation build has no paths).
trial works on the copies Maps/COOP/TMP_ClimbSwap_* (git-ignored). Report: Saved/Berlin/climb/swap/<stage>_<map>_<trial|real>.json"""
import contextlib
import io
import json
import math
import os
import sys
import traceback

import unreal

ROOT = 'D:/UE5Projects/RTS_Survival/'
sys.path[:0] = [ROOT + 'Source/Tools/BerlinMap', ROOT + 'Source/Tools/BerlinMap/soundscape']
import berlin_map_build as bmb
import berlin_nav_check
import sc_links

MAPS = {'sp': '/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin', 'coop': '/Game/RTS_Survival/Maps/COOP/Coop_Berlin'}
WHICH, RUN, STAGE = os.environ['CLIMB_MAP'], os.environ['CLIMB_RUN'], os.environ['CLIMB_STAGE']
TARGET = MAPS[WHICH] if RUN == 'real' else '/Game/RTS_Survival/Maps/COOP/TMP_ClimbSwap_' + WHICH
TABLE = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinRuinKit/Model/Climbable/climbable.json'
OUT = ROOT + 'Saved/Berlin/climb/swap/%s_%s_%s.json' % (STAGE, WHICH, RUN)
KIT = '/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_'
CHARACTER_FILTER = '/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_Characters'
# label of the ruin that goes, without RUIN_ -> its climbable version
SWAPS = {
    'B3_Facade4St_0140': 'C3', 'B2_Facade2St_A_0136': 'C1',                                   # central road
    'B2_Facade2St_A_0277': 'C1', 'B5_CornerL_0677': 'C5',                                     # north road, on both sides
    'B2_Facade2St_B_0262': 'C2', 'E7_HalfHouse_B_0548': 'C6', 'B5_CornerL_0631': 'C5',        # near the start, and between the roads
    'B2_Facade2St_B_0199': 'C2', 'E7_HalfHouse_A_0389': 'C6',                               # south road
    'E7_HalfHouse_A_0502': 'C6', 'E7_HalfHouse_A_0434': 'C6',
    'B4_Firewall_0258': 'C4', 'B5_CornerL_0457': 'C5', 'B2_Facade2St_A_0308': 'C1',           # the western end
}
if RUN == 'trial' and os.environ.get('CLIMB_LIST'):       # a json file with other swaps to try, {old id: C1..C6}
    SWAPS = json.load(open(os.environ['CLIMB_LIST']))
# Loose cover that cuts the ground beside a ruin off from its yard: a man who steps past the stairs there finds no way back.
CLEAR = [name for name in os.environ.get('CLIMB_CLEAR', '').split(',') if name]
# Besides the yard and the road: right behind the ruin and on the ground floor, where men end who step past the foot of the stairs.
STARTS = (('yard', -1300.0, 0.0), ('front', 900.0, 0.0), ('behind left', -620.0, -250.0), ('behind', -620.0, 0.0), ('behind right', -620.0, 250.0),
          ('inside left', -230.0, -200.0), ('inside', -230.0, 0.0), ('inside right', -230.0, 200.0))
report = {'map': TARGET, 'run': RUN, 'swapped': [], 'paths': {}, 'problems': []}


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()


def nav_problems():
    with contextlib.redirect_stdout(io.StringIO()):
        return berlin_nav_check.run()


def swap():
    rows = json.load(open(TABLE))
    editor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    by_label = {}
    for actor in actors():
        by_label.setdefault(actor.get_actor_label(), []).append(actor)
    for old_id, cid in SWAPS.items():
        found = by_label.get('RUIN_' + old_id, [])
        kind = old_id.rsplit('_', 1)[0]
        if len(found) != 1 or found[0].get_class().get_name() != 'BP_BerlinRuin_%s_C' % kind:
            report['problems'].append('%s: found %d' % (old_id, len(found)))
            continue
        old = found[0]
        place, folder, tags, scale = old.get_actor_transform(), old.get_folder_path(), old.tags, old.get_actor_scale3d()
        if max(abs(v - 1.0) for v in (scale.x, scale.y, scale.z)) > 0.001 or old.get_attached_actors() or old.get_attach_parent_actor():
            report['problems'].append('%s: scaled or attached' % old_id)
            continue
        blueprint = unreal.EditorAssetLibrary.load_blueprint_class(KIT + rows[cid]['piece'])
        new = editor.spawn_actor_from_class(blueprint, place.translation, place.rotation.rotator())
        new.set_actor_transform(place, False, True)
        new.set_actor_label('RUIN_%s_%s' % (rows[cid]['piece'], old_id.rsplit('_', 1)[1]))
        new.set_folder_path(folder)
        new.tags = tags
        name = old.get_name()
        editor.destroy_actor(old)
        report['swapped'].append({'gone': name, 'new': new.get_name(), 'label': new.get_actor_label(), 'id': cid})


def clear():
    for actor in actors():
        if actor.get_actor_label() in CLEAR:
            report.setdefault('cleared', []).append(actor.get_actor_label())
            unreal.get_editor_subsystem(unreal.EditorActorSubsystem).destroy_actor(actor)
    if sorted(report.get('cleared', [])) != sorted(CLEAR):
        report['problems'].append('cleared %s of %s' % (report.get('cleared'), CLEAR))


def find_swapped():
    by_label = {a.get_actor_label(): a for a in actors()}
    pieces = {cid: row['piece'] for cid, row in json.load(open(TABLE)).items()}
    for old_id, cid in SWAPS.items():
        label = 'RUIN_%s_%s' % (pieces[cid], old_id.rsplit('_', 1)[1])
        if label not in by_label or 'RUIN_' + old_id in by_label:
            report['problems'].append('%s is not swapped' % old_id)
        else:
            report['swapped'].append({'new': by_label[label].get_name(), 'label': label, 'id': cid})


def paths():
    """From the nearest open ground of the yard and from the road in front, up to every floor and every cover point."""
    rows = json.load(open(TABLE))
    nav = [a for a in actors() if isinstance(a, unreal.RecastNavMesh) and a.get_actor_label().endswith('Character')][0]
    filt = unreal.EditorAssetLibrary.load_blueprint_class(CHARACTER_FILTER)
    by_name = {a.get_name(): a for a in actors()}
    for entry in report['swapped']:
        actor, row = by_name[entry['new']], rows[entry['id']]
        place, foot = actor.get_actor_transform(), actor.get_actor_location()
        goals = []
        for zone in row['zones']:
            if zone['name'].startswith('F'):
                (x0, y0, z0), (x1, y1, z1) = zone['stand']
                goals.append((zone['name'], 0.5 * (x0 + x1), 0.5 * (y0 + y1), z1))
                goals += [('%s cover %d' % (zone['name'], i),) + tuple(point_of(c)) for i, c in enumerate(zone['cover'])]
        results = {}
        for start_name, sx, sy in STARTS:
            start = place.transform_location(unreal.Vector(sx, sy, 0.0))
            reach = 500.0 if start_name in ('yard', 'front') else 60.0
            on_mesh = unreal.NavigationSystemV1.project_point_to_navigation(world(), start, nav, filt, unreal.Vector(reach, reach, 300.0 if reach > 100 else 90.0))
            if on_mesh is None and reach < 100.0:
                continue        # rubble or a wall: nobody stands there
            start = on_mesh or start
            for goal in goals:
                end = place.transform_location(unreal.Vector(*goal[1:]))
                path = unreal.NavigationSystemV1.find_path_to_location_synchronously(world(), start, end, nav, filt)
                points = path.path_points if path and path.is_valid() else []
                last = points[-1] if points else None
                good = bool(points) and not path.is_partial() and abs(last.z - end.z) < 130.0 and math.hypot(last.x - end.x, last.y - end.y) < 130.0
                results['%s -> %s' % (start_name, goal[0])] = [good, round(path.get_path_length()) if points else None,
                                                             round(last.z - foot.z) if points else None]
        report['paths'][entry['label']] = results
        for key, value in results.items():
            if not value[0]:
                report['problems'].append('%s %s %s' % (entry['label'], key, value))


def point_of(cover):
    values = cover.get('at') or cover.get('location') or cover.get('point') if isinstance(cover, dict) else cover
    return [float(v) for v in values[:3]]


def nav_ready():
    if unreal.NavigationSystemV1.is_navigation_being_built(world()):
        return False
    navs = unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.RecastNavMesh)
    return len(navs) > 0 and all(n.get_actor_bounds(False)[1].x > 0.0 for n in navs)


def rebuild():
    unreal.SystemLibrary.execute_console_command(world(), 'RebuildNavigation')


def check():
    report['nav'] = nav_problems()
    if report['nav']:
        report['problems'].append('lanes: ' + str(report['nav']))
    find_swapped()
    paths()
    report['problems'] += sc_links.problems(unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.Actor))
    if WHICH == 'coop':
        report['gate'] = str(unreal.CoopBerlinAuthoring.gate_problem(world()))


def save():
    if report['problems']:
        report['saved'] = False
        return
    report['saved'] = unreal.EditorLoadingAndSavingUtils.save_map(world(), TARGET)
    report['still_dirty'] = [p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()]


def write():
    json.dump(report, open(OUT, 'w'), indent=1)
    unreal.log_warning('CLIMB_APPLY %s %s %s: %d swapped, saved %s, %d problems' % (
        STAGE, WHICH, RUN, len(report['swapped']), report.get('saved'), len(report['problems'])))


def place():
    try:
        opened = unreal.EditorLoadingAndSavingUtils.load_map(MAPS[WHICH])
        assert opened.get_path_name().split('.')[0] == MAPS[WHICH], 'the map did not open'
        rebuild()
        report['nav'] = nav_problems()
        swap()
        clear()
        rebuild()
        save()
    except Exception:
        report['problems'].append(traceback.format_exc())
    write()


FINISH = [rebuild, check, save]
state = {'ticks': 0, 'quiet': 0, 'step': 0}


def tick(_delta):
    state['ticks'] += 1
    opened = world() is not None and world().get_path_name().split('.')[0] == TARGET
    state['quiet'] = state['quiet'] + 1 if opened and nav_ready() else 0
    if state['quiet'] < 30 and state['ticks'] < 60000:
        return
    try:
        assert state['quiet'], 'the map or its navigation never got ready'
        state['quiet'] = 0
        FINISH[state['step']]()
        state['step'] += 1
    except Exception:
        report['problems'].append(traceback.format_exc())
        state['step'] = len(FINISH)
    if state['step'] == len(FINISH):
        unreal.unregister_slate_post_tick_callback(HANDLE)
        write()
        unreal.SystemLibrary.quit_editor()


if STAGE == 'place':
    place()
elif STAGE == 'finish':
    HANDLE = unreal.register_slate_post_tick_callback(tick)

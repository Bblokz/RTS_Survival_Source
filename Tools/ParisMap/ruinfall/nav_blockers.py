"""nav_blockers.py: for every RTS_RUINFALL NAV line of a match log (env LOG), which navigation boxes and which solid things of the
map cover that spot. Read only: loads Coop_Paris, saves nothing."""
import math
import os
import re

import unreal

text = open(os.environ['LOG'], encoding='utf-8', errors='replace').read()
checks = {}
for a, f, x, y in re.findall(r'NAV (\S+) free=(\d) place=(-?\d+),(-?\d+)', text):
    checks[a] = (int(f), float(x), float(y))
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level('/Game/RTS_Survival/Maps/COOP/Coop_Paris'
                                                                    if 'MAP' not in os.environ else os.environ['MAP'])
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
boxes = []
solid = []
GROW = 40.0
for a in actors:
    for b in a.get_components_by_class(unreal.BoxComponent):
        if b.get_editor_property('dynamic_obstacle'):
            boxes.append((a, b, b.get_world_transform(), b.get_scaled_box_extent()))
unreal.log('RUINFALL boxes %d actors %d' % (len(boxes), len(actors)))


def cover(x, y):
    out = []
    for a, b, t, e in boxes:
        yaw = math.radians(t.rotation.rotator().yaw)
        dx, dy = x - t.translation.x, y - t.translation.y
        u, v = dx * math.cos(yaw) + dy * math.sin(yaw), -dx * math.sin(yaw) + dy * math.cos(yaw)
        if abs(u) < e.x + GROW and abs(v) < e.y + GROW:
            out.append('%s(%s, %.0fx%.0f, off %.0f,%.0f)' % (a.get_actor_label(), b.get_name(), 2 * e.x, 2 * e.y, u, v))
    return out


world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
for name, (free, x, y) in sorted(checks.items(), key=lambda p: p[1][0]):
    hits = unreal.SystemLibrary.line_trace_multi(world, unreal.Vector(x, y, 4000), unreal.Vector(x, y, -500), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                 True, [], unreal.DrawDebugTrace.NONE, False) or []
    things = ['%s@%.0f' % (h.to_tuple()[9].get_actor_label() if h.to_tuple()[9] else '?', h.to_tuple()[4].z) for h in hits][:4]
    unreal.log('RUINFALL NAVBOX free=%d %s | %s | %s' % (free, name, '; '.join(cover(x, y)), ', '.join(things)))

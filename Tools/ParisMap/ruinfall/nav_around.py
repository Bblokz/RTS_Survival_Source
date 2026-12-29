"""nav_around.py: is there baked navigation around the spots of the NAV lines of a match log (path below)? Read only, saves nothing."""
import math
import re

import unreal

text = open('D:/UE5Projects/RTS_Survival/Saved/Paris/mission/play/1226_100222_Play/host.log', encoding='utf-8', errors='replace').read()
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
filt = unreal.EditorAssetLibrary.load_blueprint_class('/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_Characters')
nav = next(n for n in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.RecastNavMesh)
           if n.get_actor_label().replace('RecastNavMesh-', '') == 'Character')


def free(x, y):
    p = unreal.NavigationSystemV1.project_point_to_navigation(world, unreal.Vector(x, y, 300), nav, filt, unreal.Vector(30, 30, 1500))
    p = p if isinstance(p, unreal.Vector) else (p[-1] if p else None)
    return p is not None and abs(p.x - x) < 45 and abs(p.y - y) < 45


unreal.log_warning('RUINFALL control street free=%s' % [free(12700.0, 9878.0), free(12374.0, 16880.0), free(12593.0, 14305.0)])
rows = re.findall(r'NAV (\S+) free=(\d) place=(-?\d+),(-?\d+)', text)
for a, f, x, y in sorted(set(rows), key=lambda r: r[1]):
    x, y = float(x), float(y)
    rings = []
    for r in (60, 120, 200, 300, 450):
        rings.append('%d:%s' % (r, ''.join('#' if free(x + r * math.cos(k * math.pi / 4), y + r * math.sin(k * math.pi / 4)) else '.' for k in range(8))))
    unreal.log_warning('RUINFALL AROUND free=%s %s %s' % (f, a, '  '.join(rings)))

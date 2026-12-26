"""Runs the placement on Ger_Warschau in memory and reports; NEVER saves. ten_cmd.sh war_dry_place.py dry -nullrhi"""
import collections
import importlib.util
import json
import os
import sys
import time

import unreal

SAVED = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/tenements/'
MAP = '/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau'
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain')
import warsaw_common as pc  # noqa: E402

unreal.EditorLoadingAndSavingUtils.load_map(MAP)
pc.load_layout()
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if hasattr(pc, 'without_graphics'):
    pc.without_graphics()
spec = importlib.util.spec_from_file_location('ten_place', SAVED + ('place.py' if os.path.exists(SAVED + 'place.py') else 'place_draft.py'))
pl = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pl)
out = {}
sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for turn in (1, 2):                                                          # the second run must clear the first
    t = time.time()
    count = pl.run(world)
    mine = [a for a in sub.get_all_level_actors() if a.get_actor_label().startswith(pl.PREFIX)]
    out['run%d' % turn] = dict(count=count, actors=len(mine), seconds=round(time.time() - t, 1))
inst, by_class = 0, collections.Counter()
for a in mine:
    by_class[a.get_class().get_name().split('_')[0]] += 1
    for c in a.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent):
        inst += c.get_instance_count()
zs = [a.get_actor_location().z for a in mine]
out.update(instances=inst, z=[round(min(zs)), round(max(zs))], levels=dict(collections.Counter(str(round(z / 100)) for z in zs).most_common(8)), saved=False)
json.dump(out, open(SAVED + 'dry_place.json', 'w'), indent=1, default=str)
unreal.log_warning('WAR_TEN DRY ' + json.dumps(out, default=str))

"""Authors the two loop clips straight from their boundary-pose sources and checks the toolkit (ce_clip_tools) end to end:
  AN_CrewEscape_CrawlLoop  = RT_anim_Prone_Fwd_Loop_R (starts and ends in P_Prone, ~64 cm forward per cycle)
  AN_CrewEscape_FallLoop   = RT_MM_Fall_Loop, root flattened (in place: C++ flies the arc)
  AN_CrewEscape_Emerge_Crawl = two crawl cycles, root rebased to start at the origin (out from under the hull)
Headless: UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi ...
"""
import json
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_clip_tools as T  # noqa: E402

result = {}
# The source cycle does not quite close (2.7 cm at the left forearm): blend its tail onto P_Prone.
crawl = T.blend_to_pose(T.sample(T.load('RT_anim_Prone_Fwd_Loop_R')), T.boundary_key('P_Prone'), 6, 'tail')
result['CrawlLoop'] = T.write_clip('AN_CrewEscape_CrawlLoop', crawl)
fall = T.flatten_root(T.sample(T.load('RT_MM_Fall_Loop')))
result['FallLoop'] = T.write_clip('AN_CrewEscape_FallLoop', fall, template='RT_MM_Fall_Loop')
emerge_crawl = T.rebase_root(T.concat(crawl, crawl), 'start')
result['Emerge_Crawl'] = T.write_clip('AN_CrewEscape_Emerge_Crawl', emerge_crawl)
result['seams'] = T.seam_report([
    ('AN_CrewEscape_CrawlLoop', 'start', 'P_Prone'), ('AN_CrewEscape_CrawlLoop', 'end', 'P_Prone'),
    ('AN_CrewEscape_FallLoop', 'start', 'P_Air'), ('AN_CrewEscape_FallLoop', 'end', 'P_Air'),
    ('AN_CrewEscape_Emerge_Crawl', 'start', 'P_Prone'), ('AN_CrewEscape_Emerge_Crawl', 'end', 'P_Prone'),
])
result['root_CrawlLoop'] = T.root_track('AN_CrewEscape_CrawlLoop', 4)
result['root_FallLoop'] = T.root_track('AN_CrewEscape_FallLoop', 4)
result['root_Emerge_Crawl'] = T.root_track('AN_CrewEscape_Emerge_Crawl', 4)
result['floor_CrawlLoop'] = T.floor_report('AN_CrewEscape_CrawlLoop')
text = json.dumps(result, indent=1, default=str)
print('[CE_LOOPS]', text)
with open('D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/author_loops.json', 'w') as handle:
    handle.write(text)

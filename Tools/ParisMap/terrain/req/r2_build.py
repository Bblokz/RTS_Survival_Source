import os
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain/req/setup.py").read())
import paris_dress_place as pd; importlib.reload(pd)
import others_keep; importlib.reload(others_keep)
pc.open_map()
print("actors before", others_keep.snapshot())
pm.step_materials(); pm.step_landscape(); pm.step_fit_level_actors(); pm.step_skirt(); pm.step_sky(); pm.step_markers()
pm.step_grey(); pm.step_nav_areas(); pm.step_light()
pd.step_city(); pd.step_backs(); pd.step_gaps(); pd.step_feet_and_belt(); pd.step_roads_and_ends(); pd.step_marks(); pd.step_haze()
_keep = pd._load().get("round", 0) >= 8 and any(n.startswith("PAR_LIVING_") for n in others_keep.BEFORE)      # the first living set stands well: placing it again by its rules moves or drops pieces
imp.run_all(skip=("living",) if _keep else ())     # living comes last in it: it looks at what stands
print("house tags and attachments put back:", others_keep.restore())
pm.step_carousel(); pm.step_metro_gap()
if not _keep: pd.step_barrel_fires()             # kept barrels already burn with their final effect
pd.step_metro_edge(); pd.step_monument(); pd.step_yard_rails(); pd.step_paving(); pd.step_sludge(); pd.step_piles(); pd.step_turn_room(); pd.step_rims()
print("MISSING ASSETS:", sorted(pc.MISSING) if pc.MISSING else "none")
_o = others_keep.check(os.environ.get("PARIS_TAG", "r1")); print("actors of other teams:", {k: (len(v) if isinstance(v, (list, dict)) else v) for k, v in _o.items()}, "NOT ALLOWED:", _o["not_allowed"][:40])

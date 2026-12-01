"""Real pass of the sink-death change (2026-12-01), for a fresh -nullrhi Ger_Berlin editor started AFTER the owner's
editor has closed Ger_Berlin (it holds BP_Church_* and the map: save error 32 / lost edits otherwise).

Send through npoi_cmd.py in this order (NPOI_CMD = Saved/BerlinPOI/sink/cmd):
  1. this file          -> records NPOI_EXPECT_MTIME, saves the church sink (church_assets.apply_sink_death), swaps the
                           column and attaches the riders (sink_death_migrate.py)
  2. coord_navwait.py   -> nav rebuild
  3. Saved/BerlinPOI/sink/step3_checks.py -> boulevard + church checks with lanes, berlin_nav_check (expect 45/88 PASS,
                           0 FAIL, 0 nav problems; column paths 45/50 m)
  4. npoi_save.py       -> guarded save (refuses if the umap changed on disk since step 1)
BP_BLV_VictoryColumn and its holes instances are already saved (boulevard_column_bp.py, 2026-12-01 15:04).
"""
import importlib
import os
import sys

import unreal

NPOI_EXPECT_MTIME = os.path.getmtime("D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions/Ger_Berlin.umap")
globals()["NPOI_EXPECT_MTIME"] = NPOI_EXPECT_MTIME
print("map mtime", NPOI_EXPECT_MTIME)

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/church")
import church_assets as CA  # noqa: E402
importlib.reload(CA)
CA.apply_sink_death()

exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/newpois/sink_death_migrate.py").read())

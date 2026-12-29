#!/bin/bash
# Makes the flat test map again and builds its navigation. Needs the assets of build.sh.
source D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/mission/content/unreal_run.sh
may_change_assets || exit 1
commandlet content_flat $C/make_flat_map.py || exit 1
bash $W/mission/job.sh nav

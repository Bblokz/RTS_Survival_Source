#!/bin/bash
# Makes or refreshes all assets of the mission (data assets, strip material, director, stages) and the flat test map without its
# navigation (flat_nav.sh). Safe to run again.
source D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/mission/content/unreal_run.sh
python $C/check_content.py || exit 1
may_change_assets || exit 1
commandlet content_build $C/build_all.py || exit 1
# A fresh editor: it reads the Blueprints as they were saved, with all their values.
commandlet content_flat $C/make_flat_map.py

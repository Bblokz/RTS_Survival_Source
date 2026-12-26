#!/bin/bash
# Makes or refreshes all assets of the mission (data assets, grain truck, director, stages) and the flat test map without its
# navigation (flat_nav.sh). Safe to run again.
source D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/mission/content/unreal_run.sh
python $C/check_content.py || exit 1
may_change_assets || exit 1
commandlet content_build $C/build_all.py

#!/bin/sh
# prepare.sh   After a change of terrain's heights: models that follow the ground, FBX, placement.json, instances.json, nav_points.json. No Unreal.
set -e; export PYTHONDONTWRITEBYTECODE=1; cd D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawRiver
python D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/river/wr_shore.py
sh run_blender.sh wr_build.py --export | grep -E "walk surface|Slipway_.: z|rror"
cd D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/river; python wr_layout.py; python wr_points.py

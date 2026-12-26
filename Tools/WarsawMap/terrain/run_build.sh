#!/bin/bash
# run_build.sh <tag> [r1_build|r2_build]   builds the map without the graphics card: place, nav check, save. WARSAW_NOSAVE=1: trial.  WARSAW_DEV=1: Development editor.
T=D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain
L=D:/UE5Projects/RTS_Survival/Saved/Warsaw; rm -f $L/terrain/ready_livingcity.txt; cp $L/livingcity/READY.txt $L/terrain/ready_livingcity.txt 2>/dev/null || echo "Living City: no READY.txt, this build leaves it out"
WARSAW_BOOT=$T/req/${2:-r2_build}.py WARSAW_TAG=$1 bash $T/run_editor.sh null 1500 $T/req/settle.py $T/req/nav_save.py

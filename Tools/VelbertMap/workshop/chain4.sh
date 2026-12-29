#!/bin/bash
# chain4.sh <tag> <steps> [only]   build in a commandlet, then the logic test and one picture batch
cd /d/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/workshop
sh ue.sh build_$1 workshop_build.py WS_STEPS=$2 WS_ONLY=$3
grep -aq "RESULT OK" V:/RR_Velbert/workshop/logs/build_$1.log || { echo "build failed: no test, no pictures"; exit 1; }
sh ed.sh workshop_test.py test_$1
KIND=gpu sh ed.sh workshop_pics.py pics_$1 TAG=$1

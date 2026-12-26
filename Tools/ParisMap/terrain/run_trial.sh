#!/bin/bash
# run_trial.sh <gen folder> <tag>   builds the map from that folder without graphics, checks and drives it, saves no map
T=D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain
PARIS_GEN=$1 PARIS_NOSAVE=1 bash $T/run_play.sh $2 1500 $T/req/r2_build.py $T/req/settle.py $T/req/nav_save.py $T/req/route_probe.py $T/req/odd_things.py $T/req/drive.py

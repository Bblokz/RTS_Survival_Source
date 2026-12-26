#!/bin/bash
# run_shots.sh <tag> [request.py ...]   the fixed pictures of the saved map (nothing is saved). WARSAW_VIEWS="01,05": only these
T=D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain; TAG=$1; shift
WARSAW_TAG=$TAG bash $T/run_pics.sh gpu 1500 $T/req/load.py $T/req/settle.py "$@" $T/req/shots.py

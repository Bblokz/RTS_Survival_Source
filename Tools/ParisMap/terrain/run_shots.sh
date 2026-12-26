#!/bin/bash
# run_shots.sh <tag> [request.py ...]   pictures of the saved map (nothing is saved)
T=D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain; TAG=$1; shift
PARIS_DEV=1 PARIS_TAG=$TAG bash $T/run_editor.sh gpu 1500 $T/req/load.py "$@" $T/req/shots.py

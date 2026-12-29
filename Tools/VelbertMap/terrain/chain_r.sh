#!/bin/bash
# chain_r.sh <tag>   build, resave, pictures; stops at the first failure.
T=D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain; L=V:/RR_Velbert/terrain/logs
bash $T/run_build.sh build $1 > $L/build_$1.txt 2>&1 || { echo build failed; tail -30 $L/build_$1.txt; exit 1; }
bash $T/run_build.sh resave $1 > $L/resave_$1.txt 2>&1 || { echo resave failed; tail -30 $L/resave_$1.txt; exit 1; }
VELBERT_TAG=$1 VELBERT_CHANNEL=terrain-pics bash $T/run_editor.sh gpu 1500 $T/req/pics.py > $L/pics_$1.txt 2>&1 || { echo pictures failed; tail -30 $L/pics_$1.txt; exit 1; }
echo done

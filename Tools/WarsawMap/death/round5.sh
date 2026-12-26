#!/bin/bash
# Build, Blueprints and data asset, tests, then the three fire scenes without graphics card. usage: round5.sh <tag>
D=D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death
python $D/../shared_build.py dev death 2>&1 | tail -4 | cut -c1-250
[ ${PIPESTATUS[0]} = 0 ] || { echo BUILD_FAILED; exit 1; }
DEA_STEPS=blueprints sh $D/run_assets.sh $D/build_assets.py assets_$1 | grep -v "LogInit" | cut -c1-260
bash $D/tests.sh $1 RTS.WarsawDeath
for N in ${2:-fight order flame}; do echo "== $N"; bash $D/play_script.sh $D/scripts/$N.txt $N null | grep -E "exit|DONE|Fatal|Assert"; done

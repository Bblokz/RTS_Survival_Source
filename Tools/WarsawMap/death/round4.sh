#!/bin/bash
# Build and tests, the data asset, then the four fire runs without graphics card.
D=D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death
bash $D/build_test.sh ${1:-4} || exit 1
grep -E "WARDEA|exit" <(DEA_STEPS=blueprints DEA_ONLY=DA_WAR_PurpleDeath sh $D/run_assets.sh $D/build_assets.py assets8)
for N in times flame fight order; do echo "== $N"; bash $D/play_script.sh $D/scripts/$N.txt $N null | grep -E "exit|DONE|Fatal|Assert"; done

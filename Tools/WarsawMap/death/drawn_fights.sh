#!/bin/bash
# drawn_fights.sh [null|gpu]: twenty flame fights in two games, one slot for both; with rendering as "gpu".
D=/d/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death; W=D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death
export MAP=/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau MSYS_NO_PATHCONV=1
MODE=${1:-gpu}; SLOT=$MODE; [ $MODE = null ] && SLOT=ue
if [ -z "$IN_SLOT" ]; then
  IN_SLOT=1 python $W/../run_locked.py $SLOT death --wait 240 -- sh $W/drawn_fights.sh $MODE; exit $?
fi
export IN_SLOT
for G in a b; do
  sh $W/play_script.sh $W/scripts/fight_$G.txt fight_${G}_$MODE $MODE | grep "DONE\|exit\|Fatal"
  python $W/drawn_report.py fight_${G}_$MODE; python $W/kneel_report.py fight_${G}_$MODE
done

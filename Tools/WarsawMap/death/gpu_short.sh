#!/bin/bash
# The last short picture job (make_short.py): new heap, two pavements, a tram line, cost by part. About 8 minutes on the graphics card. Writes down who else draws on it.
D=D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death; O=D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/runs
if [ -z "$IN_SLOT" ]; then
  IN_SLOT=1 python $D/../run_locked.py gpu death --wait 240 -- sh $D/gpu_short.sh; exit $?
fi
L=D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/logs/assets_heap.log; { grep -q "WARDEA DONE fails=0" $L && ! grep -q "Error saving" $L; } || { echo ASSETS_NOT_READY; exit 3; }
( while true; do date +%T; nvidia-smi pmon -c 1 | awk '$4 ~ /^[0-9]+$/ && $4 > 3'; sleep 15; done ) > $O/short_card.txt 2>&1 &
W=$!
MAP=/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau bash $D/play_script.sh $D/scripts/short.txt short gpu | grep "PD_MEASURE\|DONE\|exit\|Fatal"
kill $W; grep -h "WAR_GROUND at\|WAR_PLATES" $O/short.log | cut -c1-420

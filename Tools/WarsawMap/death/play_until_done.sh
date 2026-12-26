#!/bin/bash
# One script on Ger_Warschau without pictures; again if the PC ran out of memory. usage: play_until_done.sh <script name>
D=D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death; L=D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/runs/$1.log
for n in 1 2 3 4; do
  MAP=/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau bash $D/play_script.sh $D/scripts/$1.txt $1 2>&1 | tail -2 | cut -c1-200
  grep -aq "PD_SCRIPT DONE" $L && break
  sleep 120
done
python $D/hurt_report.py $1

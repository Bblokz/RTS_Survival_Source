#!/bin/bash
# numbers.sh: twenty blooms with plates, the check of object numbers off and on in turn. Says for each how high the growth read the street.
export MAP=/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau
bash /d/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death/play_script.sh Source/Tools/WarsawMap/death/scripts/numbers.txt numbers null | grep "DONE\|exit\|Fatal"
grep -h "exec WAR.Death.CheckNumbers\|street level\|old funnel" D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/runs/numbers.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-170

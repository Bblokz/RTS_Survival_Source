#!/bin/bash
# Twenty flame squads with factor 2, every second bloom without plates; says what the soldiers of a lost fight held.
D=/d/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death
export MAP=/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau
bash $D/play_script.sh $D/scripts/plates_ab.txt plates_ab null | grep "DONE\|exit\|Fatal"
python D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death/drawn_report.py plates_ab
python D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death/cover_report.py plates_ab
grep -h "WAR_PLATES" D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/runs/plates_ab.log | sed 's/.*WAR_PLATES //'

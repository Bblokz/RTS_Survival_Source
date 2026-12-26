#!/bin/bash
# Shared build, then the unit scenes on Ger_Warschau without pictures.
D=D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death
python $D/../shared_build.py dev death 2>&1 | tail -4 | cut -c1-300
[ ${PIPESTATUS[0]} = 0 ] || { echo BUILD_FAILED; exit 1; }
MAP=/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau bash $D/play_script.sh $D/scripts/units.txt units 2>&1 | tail -3 | cut -c1-300
python $D/fire_report.py units

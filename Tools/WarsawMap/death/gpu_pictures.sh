#!/bin/bash
# The last pictures of this package on the round 6 map (make_final.py), one stay of about 8 minutes on the graphics card.
D=D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death
if [ -z "$IN_SLOT" ]; then
  IN_SLOT=1 python $D/../run_locked.py gpu death --wait 240 -- sh $D/gpu_pictures.sh; exit $?
fi
L=D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/logs/assets_11.log; { grep -q "WARDEA DONE fails=0" $L && ! grep -q "Error saving" $L; } || { echo ASSETS_NOT_READY; exit 3; }
MAP=/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau bash $D/play_script.sh $D/scripts/final.txt final gpu

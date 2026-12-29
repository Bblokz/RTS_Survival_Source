#!/bin/bash
# run7.sh   slot7.sh as soon as the DebugGame library is there; a failed link of anybody deletes it
D=D:/UE5Projects/RTS_Survival/Binaries/Win64/UnrealEditor-RTS_Survival-Win64-DebugGame.dll
for k in 1 2 3 4 5 6; do
  until [ -e $D ]; do sleep 15; done
  python D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/run_locked.py ue vel-workshop --wait 240 --debuggame -- sh D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/workshop/slot7.sh; X=$?
  [ $X != 76 ] && { echo "slot7 exit $X"; exit $X; }
  echo "no library in my slot, once more $(date +%H:%M)"
done

#!/bin/bash
# film7.sh <tag>   the slates of the trial folder (no graphics), then the film of the big fall on a private copy of the real map with the trial mills
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/workshop; L=V:/RR_Velbert/workshop/logs
if [ -n "$STEPS" ]; then
  rm -f $L/build_$1.log; EXE=${EXE:-UnrealEditor-Cmd.exe} WS_NULLRHI=-nullrhi sh ue.sh build_$1 workshop_build.py WS_TRIAL=1 WS_BIG=1 WS_STEPS=$STEPS ${ONLY:+WS_ONLY=$ONLY}
  grep -aq "RESULT OK" $L/build_$1.log || { echo "trial build failed"; exit 1; }
  unset WS_TRIAL WS_STEPS WS_BIG WS_ONLY
fi
KIND=gpu sh ed.sh workshop_play.py play_$1 TAG=$1 FILM=fall7 REAL=1

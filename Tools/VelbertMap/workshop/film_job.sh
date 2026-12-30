#!/bin/bash
# film_job.sh <tag>   runs INSIDE one place of the gpu queue: trial build of the steps in job_steps.txt (if there are any), then the film of the big fall
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/VelbertMap/workshop; V=V:/RR_Velbert/workshop; cd $T
if [ -s $V/job_steps.txt ]; then
  S=$(powershell -NoProfile -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r'); echo "status $S, $(date '+%F %T')"
  if [ "$S" != HANDS_OFF ]; then
    WS_TRIAL=1 WS_BIG=1 WS_STEPS=$(cat $V/job_steps.txt) timeout 900 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject -run=pythonscript -script="$T/workshop_build.py" \
      -unattended -nosplash -NoLiveCoding -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$V/logs/build_$1.log > /dev/null 2>&1
    grep -aE "RESULT|Error saving|LogPython: Error" $V/logs/build_$1.log | sed 's/.*WSP //' | cut -c1-260 | tail -20
  fi
fi
echo "film $(date '+%F %T')"
TAG=$1 FILM=${FILM:-fall8} REAL=1 DEV=1 KIND=gpu sh ed.sh workshop_play.py play_$1 inside

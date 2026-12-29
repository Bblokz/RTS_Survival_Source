#!/bin/bash
# Runs scripts of this folder in Unreal, one process each, without the graphics card, under one machine slot.
# usage: bash run_ue.sh <script without .py> [more scripts]     PDU_UNITS=Crawler,Ram: see the scripts. Logs: Saved/PurpleFaction/units/models/Logs
R=D:/UE5Projects/RTS_Survival; HERE=$R/Source/Tools/PurpleDeathUnits/models; W=$R/Saved/PurpleFaction/units/models/Logs
if [ -z "$PDU_INSIDE" ]; then
  export PDU_INSIDE=1
  exec E:/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py ue pd-unit-models --wait 60 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" $HERE/run_ue.sh "$@"
fi
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1
for what in "$@"; do
  status=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r')
  echo "== $what, owner: $status, $(date +%H:%M:%S)"
  case $what in import*|build*) if [ "$status" = HANDS_OFF ]; then echo "HANDS_OFF: nothing changed"; exit 1; fi;; esac
  LOG=$W/$what.log
  for attempt in 1 2 3; do                       # this editor crashes at startup now and then; the script's own last line decides
    rm -f $LOG
    D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe $R/RTS_Survival.uproject \
      -run=pythonscript -script="$HERE/$what.py" -unattended -nosplash -nullrhi -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
    code=$?
    grep -q PDU_DONE $LOG && break
    echo "attempt $attempt gave no result, exit $code"
    grep -q Traceback $LOG && break
  done
  grep -aE 'PDU |PDU_|LogPython: Error|Traceback' $LOG | sed 's/^.*LogPython: //' | cut -c1-${PDU_WIDTH:-900} | tail -${PDU_LINES:-80}
  grep -qE "PDU_DONE bad=0" $LOG || exit 1
done

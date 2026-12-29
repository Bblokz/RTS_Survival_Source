#!/bin/bash
# One headless Python step on the DebugGame build, no graphics card: bash run_py.sh <script.py> [read]
# "read" changes no asset and skips the status check. Log: Saved/PurpleFaction/units/play/<script>.log
R=D:/UE5Projects/RTS_Survival; HERE=$R/Source/Tools/PurpleDeathUnits/play; OUT=$R/Saved/PurpleFaction/units/play
if [ -z "$PDP_INSIDE" ]; then
  export PDP_INSIDE=1
  exec E:/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py ue pd-units-play --wait 60 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" $HERE/run_py.sh "$@"
fi
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1
UE=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe
status=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r')
echo "owner: $status, $(date +%H:%M:%S)"
if [ "$status" = HANDS_OFF ] && [ "$2" != read ]; then echo "HANDS_OFF: nothing changed"; exit 1; fi
LOG=$OUT/${1%.py}.log
for attempt in 1 2 3; do                           # this editor crashes at startup now and then
  rm -f $LOG
  $UE $R/RTS_Survival.uproject -run=pythonscript -script="$HERE/$1" -unattended -nosplash -nullrhi -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
  grep -aqE "PDPLAY_DONE|Traceback" $LOG && break
  echo "attempt $attempt gave no result"
done
grep -aE "PDPLAY|LogPython: Error|Traceback|LogBlueprint: Error" $LOG | sed 's/^.*LogPython: //' | cut -c1-900
grep -aqE "PDPLAY_DONE .*errors=0" $LOG

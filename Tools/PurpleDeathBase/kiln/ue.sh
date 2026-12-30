#!/bin/bash
# One headless Python step on the DebugGame build, no graphics card: bash ue.sh <script.py> [uecp]     "uecp" = with the plugin that edits Blueprint graphs
R=D:/UE5Projects/RTS_Survival; HERE=$R/Source/Tools/PurpleDeathBase/kiln; OUT=$R/Saved/PurpleFaction/base/kiln
if [ -z "$PDKILN_INSIDE" ]; then
  export PDKILN_INSIDE=1
  exec E:/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py ue pd-kiln --wait 90 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" $HERE/ue.sh "$@"
fi
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1
UE=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe
status=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r'); echo "owner: $status, $(date +%H:%M:%S)"
if [ "$status" = HANDS_OFF ]; then echo "HANDS_OFF: nothing changed"; exit 1; fi
OFF=Fab,BpGeneratorUltimate; [ "$2" = uecp ] && OFF=Fab
LOG=$OUT/${1%.py}.log
for attempt in 1 2 3; do                           # this editor crashes at startup now and then
  rm -f $LOG
  $UE $R/RTS_Survival.uproject -run=pythonscript -script="$HERE/$1" -unattended -nosplash -nullrhi -nosound -NoLiveCoding -DisablePlugins=$OFF -abslog=$LOG > /dev/null 2>&1
  grep -aqE "PDKILN_DONE|Traceback" $LOG && break
  echo "attempt $attempt gave no result"
done
grep -aE "PDKILN|LogPython: Error|Traceback|LogBlueprint: Error|Failed to compile|error X[0-9]" $LOG | sed 's/^.*LogPython: //' | cut -c1-900
grep -aqE "PDKILN_DONE errors=0" $LOG

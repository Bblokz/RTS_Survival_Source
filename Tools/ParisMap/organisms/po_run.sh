#!/bin/bash
# Runs one script of this folder in a commandlet without the graphics card, under the machine lock.
# usage: bash po_run.sh script.py      Asset changes: look at Source/Tools/AgentEditor/status.ps1 first (PLAYTESTING: only new assets).
R=D:/UE5Projects/RTS_Survival
LOG=$R/Saved/Paris/organisms/$(basename $1 .py).log
powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1
for attempt in 1 2 3 4; do                       # this editor crashes at startup now and then; the script's own last line decides
  rm -f $LOG
  python $R/Source/Tools/ParisMap/run_locked.py ue paris-organisms --wait 40 --debuggame -- \
    D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe $R/RTS_Survival.uproject \
    -run=pythonscript -script="$R/Source/Tools/ParisMap/organisms/$1" -unattended -nosplash -nullrhi -NoLiveCoding \
    -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
  code=$?
  if [ $code = 75 ]; then echo "no free slot in 40 minutes"; exit 75; fi
  if grep -q PO_DONE $LOG; then break; fi
  echo "attempt $attempt gave no result, exit $code"
  if grep -q Traceback $LOG; then break; fi
done
grep -E 'PO |PO_|LogPython: Error|Traceback' $LOG | sed 's/^.*LogPython: //' | tail -70

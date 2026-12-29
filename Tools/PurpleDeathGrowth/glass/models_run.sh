#!/bin/bash
# Runs import_glass_models.py and check_glass_models.py, each in a process of its own, without the graphics card, under one machine slot.
# usage: bash models_run.sh [import] [check]        PDG_MESHES, PDG_STEPS: see import_glass_models.py
R=D:/UE5Projects/RTS_Survival; W=$R/Saved/PurpleFaction/glass_test/models
[ $# = 0 ] && set -- import check
if [ -z "$PDG_INSIDE" ]; then
  export PDG_INSIDE=1
  exec E:/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py ue pd-glass-models --wait 60 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" $R/Source/Tools/PurpleDeathGrowth/glass/models_run.sh "$@"
fi
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1
for what in "$@"; do
  status=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r')
  echo "== $what, owner: $status, $(date +%H:%M)"
  if [ "$status" = HANDS_OFF ] && [ $what = import ]; then echo "HANDS_OFF: nothing changed"; exit 1; fi
  LOG=$W/ue_$what.log
  for attempt in 1 2 3; do                       # this editor crashes at startup now and then; the script's own last line decides
    rm -f $LOG
    D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe $R/RTS_Survival.uproject \
      -run=pythonscript -script="$R/Source/Tools/PurpleDeathGrowth/glass/${what}_glass_models.py" -unattended -nosplash -nullrhi -nosound -NoLiveCoding \
      -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
    code=$?
    grep -q PDG_DONE $LOG && break
    echo "attempt $attempt gave no result, exit $code"
    grep -q Traceback $LOG && break
  done
  grep -E 'PDG |PDG_|LogPython: Error|Traceback' $LOG | sed 's/^.*LogPython: //' | cut -c1-700 | tail -40
  grep -qE "PDG_DONE (fails|bad)=0" $LOG || exit 1
done

#!/bin/bash
# Runs scripts of this folder, one after the other, each in a commandlet of its own without the graphics card, under one machine slot.
# usage: bash sp_run.sh sp_import.py sp_check.py [look]      "look" = the dry run of sp_look.py, "compile" = sp_compile.sh (end every import with it). SP_ONLY, SP_STEPS, SP_MASTER: see sp_import.py
# Asset changes: look at Source/Tools/AgentEditor/status.ps1 first (PLAYTESTING: only new assets; HANDS_OFF: none).
R=D:/UE5Projects/RTS_Survival
if [ -z "$SP_INSIDE" ]; then
  export SP_INSIDE=1
  exec python $R/Source/Tools/ParisMap/run_locked.py ue pd-models --wait 600 $([ "$SP_CONFIG" = dev ] || echo --debuggame) -- "C:/Program Files/Git/usr/bin/bash.exe" $R/Source/Tools/ParisMap/spines/sp_run.sh "$@"
fi
export PATH=/usr/bin:/mingw64/bin:$PATH
EXE=UnrealEditor-Win64-DebugGame; [ "$SP_CONFIG" = dev ] && EXE=UnrealEditor          # SP_CONFIG=dev: the Development editor
for script in "$@"; do
  status=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r')
  echo "== $script, owner: $status, $(date +%H:%M)"
  if [ "$status" = HANDS_OFF ] && [ $script = sp_import.py ]; then echo "HANDS_OFF: nothing changed"; exit 1; fi
  if [ $script = look ]; then SP_DRY=1 bash $R/Source/Tools/ParisMap/spines/sp_look.sh; continue; fi
  if [ $script = compile ] || [ $script = compile_users ]; then EXE=$EXE bash $R/Source/Tools/ParisMap/spines/sp_compile.sh ${script#compile_}; continue; fi
  LOG=$R/Saved/Paris/death2/models/$(basename $script .py).log
  for attempt in 1 2 3; do                         # this editor crashes at startup now and then; the script's own last line decides
    rm -f $LOG
    D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE-Cmd.exe $R/RTS_Survival.uproject \
      -run=pythonscript -script="$R/Source/Tools/ParisMap/spines/$script" -unattended -nosplash -nullrhi -nosound -NoLiveCoding \
      -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
    code=$?
    if grep -q SP_DONE $LOG; then break; fi
    echo "attempt $attempt gave no result, exit $code"
    if grep -q Traceback $LOG; then break; fi
  done
  grep -E 'SP |SP_|LogPython: Error|Traceback|Failed to compile|error X' $LOG | sed 's/^.*LogPython: //' | tail -80
  # The light in the cracks of the broken ground (pd-look) lies in M_PD_Spine and MI_PD_Bulge_L. sp_import.py clears both, so it is put back here, also after a crash.
  if [ $script = sp_import.py ] && grep -q "SP_CRACK needed" $LOG; then
    CRACK=$R/Saved/Paris/death2/models/crack_light.log
    rm -f $CRACK
    PD_CRACK=live D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE-Cmd.exe $R/RTS_Survival.uproject \
      -run=pythonscript -script="$R/Source/Tools/PurpleDeathGrowth/build_crack_light.py" -unattended -nosplash -nullrhi -nosound -NoLiveCoding \
      -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$CRACK > /dev/null 2>&1
    grep -E 'PDCRACK|Traceback' $CRACK | sed 's/^.*LogPython: //'
    if ! grep -q "PDCRACK_DONE live=True fails=0" $CRACK; then echo "CRACK LIGHT MISSING: run build_crack_light.py again"; exit 1; fi
  fi
  if ! grep -q SP_DONE $LOG; then exit 1; fi
done

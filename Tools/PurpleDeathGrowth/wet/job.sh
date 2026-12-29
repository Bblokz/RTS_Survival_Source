#!/bin/bash
# One turn on the graphics card: first the asset steps in wet/job_steps.txt (empty = none), then the pictures of wet/views.txt.
# Both files are read when the turn starts, so they may change while the job queues.
# The bodies wear the wet copies in this run, whatever the setting says.
# usage: run_locked.py gpu <owner> --debuggame -- bash job.sh <run name> [map]
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/PurpleDeathGrowth; L=$R/Saved/Paris/death2/look
OUT=$L/runs/$1; MAP=${2:-/Game/RTS_Survival/Maps/COOP/Coop_Paris}; mkdir -p $OUT
UE=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe
export MSYS_NO_PATHCONV=1
STEPS=$(cat $T/wet/job_steps.txt)
STATUS=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1)
echo "status $STATUS steps $STEPS" > $OUT.job
if { [ -n "$STEPS" ] || [ -f $T/wet/job_steps_cheap.txt ]; } && [[ "$STATUS" != HANDS_OFF* ]]; then
  # job_script.txt: another build script for the first trial (a frozen one); job_steps_cheap.txt: then these steps of the working script go to a second trial folder
  for PASS in 1 2; do
  [ $PASS = 1 ] && [ -z "$STEPS" ] && continue
  SCRIPT=$T/build_wet_look.py; export PD_TRIAL=Look
  [ $PASS = 1 ] && [ -f $T/wet/job_script.txt ] && SCRIPT=$(cat $T/wet/job_script.txt)
  [ $PASS = 2 ] && { [ -f $T/wet/job_steps_cheap.txt ] || break; STEPS=$(cat $T/wet/job_steps_cheap.txt); PD_TRIAL=LookCheap; }
  PD_ONLY=$STEPS timeout 1500 $UE $R/RTS_Survival.uproject -run=pythonscript -script=$SCRIPT -unattended -nosplash -nullrhi -NoLiveCoding \
    -AllowCommandletRendering -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$OUT.assets$PASS.log > /dev/null 2>&1
  echo "assets $PD_TRIAL exit $?" >> $OUT.job
  done
fi
for N in "" 2 3; do VIEWS=$T/wet/views$N.txt      # one more game for each further list
[ -f $VIEWS ] || continue
LOGTO=$OUT${N:+.$N}.log
MORE=""; HERE=$MAP
[ -f $T/wet/views$N.args ] && { HERE=$(sed -n 1p $T/wet/views$N.args); MORE=$(sed -n 2p $T/wet/views$N.args); }      # another map and one more switch for this list
timeout 1500 $UE $R/RTS_Survival.uproject $HERE $MORE -game -unattended -nosound -nosplash -NoLiveCoding -RenderOffscreen -windowed -ResX=1920 -ResY=1080 -ForceRes \
  -DisablePlugins=Fab,BpGeneratorUltimate -benchmark -fps=30 "-ExecCmds=r.VSync 0, t.MaxFPS 0, r.SetRes 1920x1080w, r.ProfileGPU.ShowUI 0" \
  "-ini:Game:[/Script/RTS_Survival.PurpleDeathGrowthSettings]:bWearsWetBodies=True" \
  -PurpleDeathScript=$VIEWS -PurpleDeathOut=$OUT -abslog=$LOGTO > /dev/null 2>&1
echo "game exit $?" >> $OUT.job
done

#!/bin/bash
# run_game.sh start|look|cost <tag>   start: picture of the first view in the running game. look: the pictures with units (req/play_look.py). cost: frame time at four views of the saved map (quiet machine).
export MSYS_NO_PATHCONV=1 VELBERT_TAG=$2
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools; W=V:/RR_Velbert/terrain/$2; mkdir -p $W; EXE=UnrealEditor-Win64-DebugGame.exe; CFG=--debuggame; BIN=DebugGame; [ -n "$VELBERT_DEV" ] && { EXE=UnrealEditor.exe; CFG=""; BIN=Development; }
MAP=${VELBERT_MAP:-/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert}
if [ "$1" = start ] || [ "$1" = look ]; then
  PY=start_view; [ "$1" = look ] && PY=play_look; LOG=V:/RR_Velbert/terrain/logs/$PY
  python $T/VelbertMap/run_locked.py gpu vel-terrain $CFG -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" $R/RTS_Survival.uproject $MAP \
    -game -windowed -ResX=1600 -ResY=900 -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate "-ExecCmds=scalability 3,py $T/VelbertMap/terrain/req/$PY.py" -abslog=$LOG.log > $LOG.lock.log 2>&1
  echo "exit $?"; grep "VELBERT_\|Fatal\|missing bUsedWith" $LOG.log | cut -c1-250; ls -la $W $W/play 2>/dev/null | grep png
else
  echo "BIN=$BIN RES=1920x1080 bash $T/PerfAudit/run_gpu_probe.sh VEL_TER_cost $MAP '-PerfProbeViews=$(python $T/VelbertMap/terrain/cost_views.py)' '-PerfProbeVariants=ShowFlag.Translucency 1|ShowFlag.Translucency 0' -PerfProbeFov=90 -PerfProbeRepeats=3 -PerfProbeWarmup=60 -PerfProbeFrames=120" > $W/cost_job.sh; NAME=$2
  python $T/VelbertMap/terrain/quiet_when_free.py 240 $CFG -- "$(cygpath -m "$(command -v bash)")" $W/cost_job.sh > $W/cost_raw.txt 2>&1
  echo "exit $?"; python $T/VelbertMap/terrain/cost_views.py $2 | tee $W/cost.txt
fi

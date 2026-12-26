#!/bin/sh
# Runs one python file in a headless commandlet (no graphics card) through the shared lock.
# usage: run_headless.sh <script.py> [logname]   (Fab off; BpGeneratorUltimate stays on, the Blueprint step needs its bridge)
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_Survival
LOG=$ROOT/Saved/Warsaw/living_river/logs/${2:-headless}.log
rm -f "$LOG"
python $ROOT/Source/Tools/WarsawMap/run_locked.py ue living-river --debuggame -- \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $ROOT/RTS_Survival.uproject \
  -run=pythonscript -script="$1" -unattended -nosplash -nullrhi -NoSound -NoLiveCoding -DisablePlugins=Fab -abslog=$LOG > $LOG.out 2>&1
echo "exit=$? log=$LOG"; tail -2 $LOG.out | cut -c1-300; rm -f $LOG.out
grep -E "WARLRV|LogPython: Error|Traceback" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | tail -${LINES_MAX:-90}

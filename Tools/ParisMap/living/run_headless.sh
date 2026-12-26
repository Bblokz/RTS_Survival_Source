#!/bin/sh
# Runs one python file in a headless commandlet (no graphics card) through the Paris lock tool.
# usage: run_headless.sh <script.py> [logname]   (Fab off; BpGeneratorUltimate stays on, the Blueprint step needs its bridge)
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_Survival
LOG=$ROOT/Saved/Paris/living/logs/${2:-headless}.log
rm -f "$LOG"
python $ROOT/Source/Tools/ParisMap/run_locked.py ue paris-living --debuggame -- \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $ROOT/RTS_Survival.uproject \
  -run=pythonscript -script="$1" -unattended -nosplash -nullrhi -NoSound -NoLiveCoding -DisablePlugins=Fab -abslog=$LOG > /dev/null 2>&1
echo "exit=$? log=$LOG"
grep -E "PARLIV|LogPython: Error|Traceback" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | tail -${LINES_MAX:-80}

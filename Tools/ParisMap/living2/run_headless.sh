#!/bin/sh
# Runs one python file in a headless commandlet (no graphics card) through the Paris lock tool.
# usage: run_headless.sh <script.py> [logname]
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_Survival
LOG=$ROOT/Saved/Paris/living2/logs/${2:-headless}.log
rm -f "$LOG"
. D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2/own_settings.sh headless; shared_state before
python $ROOT/Source/Tools/ParisMap/run_locked.py ue paris-living2 --debuggame -- \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $ROOT/RTS_Survival.uproject \
  -run=pythonscript -script="$1" "$GUS" -unattended -nosplash -nullrhi -NoSound -NoLiveCoding -DisablePlugins=Fab -abslog=$LOG > /dev/null 2>&1
echo "exit=$? log=$LOG"; shared_state after
grep -E "PARLIV2|LogPython: Error|Traceback" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | tail -${LINES_MAX:-80}

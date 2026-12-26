#!/bin/sh
# Runs one python file in a headless commandlet (no graphics card) through the Warsaw lock tool.  DEV=1: Development editor (IWarsawStateful), else DebugGame.
# usage: run_headless.sh <script.py> <log name> [arguments]
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_Survival; LOG=$ROOT/Saved/Warsaw/livingcity/logs/$2.log
EXE=UnrealEditor-Win64-DebugGame-Cmd.exe; CFG=--debuggame; [ -n "$DEV" ] && { EXE=UnrealEditor-Cmd.exe; CFG=""; }
rm -f "$LOG"
python $ROOT/Source/Tools/WarsawMap/run_locked.py ue living-city --wait ${WAIT:-60} $CFG -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" $ROOT/RTS_Survival.uproject \
  -run=pythonscript -script="$1 $3" -unattended -nosplash -nullrhi -NoSound -NoLiveCoding -DisablePlugins=${OFF:-Fab} -abslog=$LOG > ${LOG%.log}.lock.txt 2>&1
echo "exit=$? log=$LOG"; tail -2 ${LOG%.log}.lock.txt | cut -c1-200
grep -E "WARLCT|LogPython: Error|Traceback|RTS_IMPACT_VFX|Fatal" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-${WIDTH:-500} | tail -${LINES_MAX:-90}

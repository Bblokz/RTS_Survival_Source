#!/bin/sh
# Runs one python file in a headless commandlet (no graphics card) through the Warsaw lock tool.
# usage: run_headless.sh <script.py> [logname] [dev]      dev = the Development editor (it has the C++ of today)
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_Survival
BIN=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64
LOG=$ROOT/Saved/Warsaw/poles/logs/${2:-headless}.log
EXE=$BIN/UnrealEditor-Win64-DebugGame-Cmd.exe; CFG=--debuggame
if [ "$3" = "dev" ] || [ "$POLES_DO" = "verify" ]; then   # the read-back of after_restart.sh never blocks a DebugGame build
  EXE=$BIN/UnrealEditor-Cmd.exe; CFG=; fi
rm -f "$LOG"
python $ROOT/Source/Tools/WarsawMap/run_locked.py ue poles $CFG -- "$EXE" $ROOT/RTS_Survival.uproject \
  -run=pythonscript -script="$1" -unattended -nosplash -nullrhi -NoSound -NoLiveCoding \
  -DisablePlugins=${DISABLE:-Fab,BpGeneratorUltimate} -abslog=$LOG > /dev/null 2>&1
echo "exit=$? log=$LOG"
grep -E "POLES|LogPython: Error|Traceback" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | tail -${LINES_MAX:-80}

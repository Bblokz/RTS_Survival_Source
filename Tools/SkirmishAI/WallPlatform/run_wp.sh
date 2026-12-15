#!/bin/sh
# Headless wall-platform editor step on the DebugGame DLL (-nullrhi pythonscript commandlet).
# usage: run_wp.sh <script.py> [env assignments...]; log Saved/SkirmishAI/WallPlatform/logs/<script>.log
export MSYS_NO_PATHCONV=1
SCRIPT="$1"
shift
for kv in "$@"; do export "$kv"; done
NAME=$(basename "$SCRIPT" .py)
mkdir -p D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/WallPlatform/logs
LOG="D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/WallPlatform/logs/$NAME.log"
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/${WP_EXE:-UnrealEditor-Win64-DebugGame-Cmd}.exe" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=pythonscript \
  -script="D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishAI/WallPlatform/$SCRIPT" \
  -nullrhi -unattended -nosplash -DisablePlugins=${WP_DISABLE:-Fab,BpGeneratorUltimate} -NoLiveCoding -abslog="$LOG" > /dev/null 2>&1
echo "exit $?"
grep -E "WP_|Error:|Traceback|  File |Exception" "$LOG" | grep -v "LogUObjectGlobals\|UTS:" | tail -60

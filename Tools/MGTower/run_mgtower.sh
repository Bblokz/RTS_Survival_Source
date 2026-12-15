#!/bin/sh
# Headless MG tower asset steps on the DebugGame DLL.
# usage: run_mgtower.sh <script.py> [steps]   (MGTOWER_STEPS for the script); log Saved/MGTower/<script>.log
export MSYS_NO_PATHCONV=1
SCRIPT="$1"
export MGTOWER_STEPS="${2:-}"
[ -z "$MGTOWER_STEPS" ] && unset MGTOWER_STEPS
NAME=$(basename "$SCRIPT" .py)
LOG="D:/UE5Projects/RTS_Survival/Saved/MGTower/$NAME.log"
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=pythonscript \
  -script="D:/UE5Projects/RTS_Survival/Source/Tools/MGTower/$SCRIPT" \
  -nullrhi -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog="$LOG" > /dev/null 2>&1
echo "exit $?"
grep -E "MGTOWER_|Error:|Traceback|  File " "$LOG" | grep -v "LogUObjectGlobals" | tail -60

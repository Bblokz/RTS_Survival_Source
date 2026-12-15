#!/bin/sh
# usage: run_nd_step.sh <ue_script.py> '<json globals>'   -> headless NomadicDeploy editor step, log Saved/MGTower/nd_<script>.log
export MSYS_NO_PATHCONV=1
export MGTOWER_ND_SCRIPT="$1"
export MGTOWER_ND_VARS="$2"
LOG="D:/UE5Projects/RTS_Survival/Saved/MGTower/nd_$(basename "$1" .py).log"
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=pythonscript \
  -script="D:/UE5Projects/RTS_Survival/Source/Tools/MGTower/nd_step_headless.py" \
  -nullrhi -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog="$LOG" > /dev/null 2>&1
echo "exit $?"
grep -E "LogPython|MGTOWER_ND|Error:" "$LOG" | grep -v "LogUObjectGlobals\|UTS:" | tail -40

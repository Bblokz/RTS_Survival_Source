#!/bin/bash
# Landing/jump agent: runs one python script headless (DebugGame binary) behind the memory gate.
#   bash run_landing_headless.sh <script.py> [label]
HERE=D:/UE5Projects/RTS_Survival/Source/Tools/CrewEscape/Anims
SCRIPT=$HERE/$1
LABEL=${2:-$(basename "$1" .py)}
LOG=D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/landing/$LABEL.log
mkdir -p D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/landing
bash D:/UE5Projects/RTS_Survival/Source/Tools/CrewEscape/memgate.sh 25 2400 || exit 2
MSYS_NO_PATHCONV=1 timeout 1500 "/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" \
  "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" -run=pythonscript -script=$SCRIPT -unattended -nopause -nosplash \
  -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep -a -E "\[CE_|Traceback|LogPython: Error|Error: .*\.py" "$LOG" | head -60

#!/bin/bash
# run_editor_py.sh <script.py (D:/...)> <log file> : like ../RunningGear/run_py.sh, but as a full editor without a window. The builder
# needs that: writing geometry into an existing mesh only works with an undo buffer, which commandlets do not have.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject -ExecutePythonScript="$1" \
  -nullrhi -unattended -nosound -nop4 -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog="$2" >/dev/null 2>&1
echo "exit $?"; grep -E "LogPython: (Error|ZZ)|Fatal|Assertion" $2 | sed 's/.*LogPython: //' | cut -c1-900 | head -200

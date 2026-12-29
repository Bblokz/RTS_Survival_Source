#!/bin/bash
# run_editor_py.sh <script.py (D:/...)> <log name> : as run_py.sh, but in a real editor without a screen. For calls that need undo,
# such as writing a skeletal mesh from geometry script, which stops a commandlet with an assertion.
export MSYS_NO_PATHCONV=1
R=${TOW_PROJECT:-V:/RR_TowBuild}; mkdir -p $R/Saved/TowFleet/logs; L=$R/Saved/TowFleet/logs/$2
timeout 550 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $R/RTS_Survival.uproject "-ExecutePythonScript=$1" -nullrhi -unattended -nosound -nop4 -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog="$L" >/dev/null 2>&1
echo "exit $?"; grep -E "LogPython: (Error|ZZ)|Fatal|Assertion" $L | sed 's/.*LogPython: //' | cut -c1-900 | head -120

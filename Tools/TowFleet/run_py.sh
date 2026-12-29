#!/bin/bash
# run_py.sh <script.py (D:/...)> <log name> : one editor Python script in the own build. It writes to the real Content.
export MSYS_NO_PATHCONV=1
R=${TOW_PROJECT:-V:/RR_TowBuild}; mkdir -p $R/Saved/TowFleet/logs; L=$R/Saved/TowFleet/logs/$2
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $R/RTS_Survival.uproject -run=pythonscript -script="$1" -nullrhi -unattended -nosound -nop4 -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog="$L" >/dev/null 2>&1
echo "exit $?"; grep -E "LogPython: (Error|ZZ)|Error:.*LiveTracks|Fatal|Assertion" $L | sed 's/.*LogPython: //' | cut -c1-900 | head -120

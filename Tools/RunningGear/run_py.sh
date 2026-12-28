#!/bin/bash
# run_py.sh <Development|DebugGame> <script.py (D:/...)> <log name>: runs one editor Python script without a graphics card.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; L=$R/Saved/RunningGear/logs/$3
[ "$1" = DebugGame ] && B=UnrealEditor-Win64-DebugGame-Cmd.exe || B=UnrealEditor-Cmd.exe
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$B" $R/RTS_Survival.uproject -run=pythonscript -script="$2" -nullrhi -unattended -nosound -nop4 -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog="$L" >/dev/null 2>&1
echo "exit $?"; grep -E "LogPython: (Error|ZZ)|Error:.*LiveTracks|Fatal|Assertion" $L | sed 's/.*LogPython: //' | cut -c1-900 | head -120

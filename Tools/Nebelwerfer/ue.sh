#!/bin/bash
# Runs one editor Python script headless in its own Development commandlet. Usage: ue.sh <script.py> [log name]
S=$1; L=${2:-$(basename "$S" .py)}
D=D:/UE5Projects/RTS_Survival
mkdir -p /d/UE5Projects/RTS_Survival/Saved/Nebelwerfer/logs
MSYS_NO_PATHCONV=1 "/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" \
  "$D/RTS_Survival.uproject" -run=pythonscript "-script=$D/Source/Tools/Nebelwerfer/$S" -unattended -nop4 -nullrhi \
  -nosplash -NoSourceControl -DisablePlugins=Fab "-abslog=$D/Saved/Nebelwerfer/logs/$L.log" > /dev/null 2>&1
echo "exit $?"
grep -E "NW_|Traceback|LogPython: Error|SavePackage.*[Ee]rror|error 32" "/d/UE5Projects/RTS_Survival/Saved/Nebelwerfer/logs/$L.log" | cut -c1-400 | tail -${3:-60}

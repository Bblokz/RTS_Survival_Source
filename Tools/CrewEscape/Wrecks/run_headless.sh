#!/bin/bash
# Usage: run_headless.sh <abs path to .py> <label>   -> log Saved/CrewEscape/Wrecks/logs/<label>.log
# Runs one -nullrhi pythonscript commandlet with the DebugGame editor binary (the Development one was unstable),
# after memgate.sh has seen 25 GB of free commit (headless editors die at load with error 1455 otherwise).
SCRIPT=$1; LABEL=$2
LOGDIR=D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Wrecks/logs
mkdir -p "$LOGDIR"
bash D:/UE5Projects/RTS_Survival/Source/Tools/CrewEscape/memgate.sh 25 2400 || { echo "exit memgate-timeout"; exit 1; }
MSYS_NO_PATHCONV=1 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=pythonscript "-script=$SCRIPT" -unattended -nopause -nosplash \
  -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate "-abslog=$LOGDIR/$LABEL.log" > "$LOGDIR/$LABEL.stdout" 2>&1
echo "exit $?"
grep -a -E "LogPython: CEW|Traceback|LogPython: Error|Python script" "$LOGDIR/$LABEL.log" | sed 's/^.*LogPython: //' | head -200

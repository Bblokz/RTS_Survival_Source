#!/bin/sh
# Runs a Python asset script headless. usage: run_assets.sh script.py [log name]. DBG=1: the DebugGame editor.
EXE=UnrealEditor-Cmd.exe; FLAG=""
if [ -n "$DBG" ]; then EXE=UnrealEditor-Win64-DebugGame-Cmd.exe; FLAG=--debuggame; fi
LOG=V:/RR_Velbert/death/logs/${2:-assets}.log
export MSYS_NO_PATHCONV=1
STATUS=$(powershell -NoProfile -File D:/UE5Projects/RTS_Survival/Source/Tools/AgentEditor/status.ps1 | head -1); echo "owner: $STATUS"
case "$STATUS" in HANDS_OFF*) exit 1;; esac
python D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/run_locked.py ue vel-death --wait 90 $FLAG -- \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject \
  -run=pythonscript -script="$1" -unattended -nosplash -nullrhi -NoLiveCoding -AllowCommandletRendering \
  -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep -E "VELDTH|LogPython: Error|error X[0-9]+|Failed to compile|Error saving" $LOG | grep -v Callstack | cut -c1-500 | tail -70

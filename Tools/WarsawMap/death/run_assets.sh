#!/bin/sh
[ -f D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/PAUSE ] && { echo PAUSED; exit 1; }                # remove that file to go on
# Runs a Python asset script headless in the Development editor (the Warsaw classes exist only there). usage: run_assets.sh script.py [log name]
# DBG=1: the DebugGame editor, enough for textures, materials and meshes; it does not block a Development build.
EXE=UnrealEditor-Cmd.exe; FLAG=""
if [ -n "$DBG" ]; then EXE=UnrealEditor-Win64-DebugGame-Cmd.exe; FLAG=--debuggame; fi
SCRIPT="$1"; LOG=D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/logs/${2:-assets}.log
export MSYS_NO_PATHCONV=1
powershell -NoProfile -File D:/UE5Projects/RTS_Survival/Source/Tools/AgentEditor/status.ps1
python D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/run_locked.py ue death --wait 90 $FLAG -- \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject \
  -run=pythonscript -script="$SCRIPT" -unattended -nosplash -nullrhi -NoLiveCoding -AllowCommandletRendering \
  -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep -E "WARDEA|LogPython: Error|error X[0-9]+|Failed to compile" $LOG | grep -v Callstack | cut -c1-900 | tail -60

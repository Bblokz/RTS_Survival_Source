#!/bin/sh
# Runs a Python asset script headless in one of the shared Unreal slots. usage: run_assets.sh script.py [log name]
SCRIPT="$1"; LOG=D:/UE5Projects/RTS_Survival/Saved/Paris/death/${2:-assets}.log
export MSYS_NO_PATHCONV=1
python D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/run_locked.py ue paris-death -- \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject \
  -run=pythonscript -script="$SCRIPT" -unattended -nosplash -nullrhi -NoLiveCoding -AllowCommandletRendering \
  -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep -E "PDASSETS|LogPython: Error|error X[0-9]+|Failed to compile|: Error:" $LOG | cut -c1-1500 | tail -30

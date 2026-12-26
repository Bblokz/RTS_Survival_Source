#!/bin/sh
# usage: pai_ue.sh <logname> [ENV=value ...]   runs pai_ue_build.py in a commandlet; log -> Saved/Paris/arcinvalides/<logname>.log
export MSYS_NO_PATHCONV=1
LOG=D:/UE5Projects/RTS_Survival/Saved/Paris/arcinvalides/$1.log; shift
for kv in "$@"; do export "$kv"; done
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=pythonscript -script="D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/arcinvalides/pai_ue_build.py" -unattended -nosplash -NoLiveCoding -AllowCommandletRendering -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep -E "PAI |BERLIN_RUIN_BP|WALL_HOLES|LogPython: Error|Error: .*Paris" "$LOG" | cut -c1-330 | tail -n 90

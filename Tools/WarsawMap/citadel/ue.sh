#!/bin/sh
# usage: ue.sh <logname> [CIT_EDITOR=dbg] [ENV=value ...]   runs ue_build.py in a commandlet (Development editor; dbg = DebugGame)
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; LOG=$R/Saved/Warsaw/citadel/logs/$1.log; shift
for kv in "$@"; do export "$kv"; done
EXE=UnrealEditor-Cmd.exe; [ "$CIT_EDITOR" = dbg ] && EXE=UnrealEditor-Win64-DebugGame-Cmd.exe
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" $R/RTS_Survival.uproject -run=pythonscript -script="$R/Source/Tools/WarsawMap/citadel/ue_build.py" -unattended -nosplash -NoLiveCoding -AllowCommandletRendering -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep -E "CITADEL |WALL_HOLES|LogPython: Error|Error: .*WAR_CIT" "$LOG" | sed 's/.*CITADEL //' | cut -c1-300 | tail -n 90

#!/bin/sh
# usage: ue.sh <script.py> <logname> [EDITOR=dev] [ENV=value ...]   one python script in a commandlet (DebugGame editor unless EDITOR=dev)
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; S=$1; LOG=V:/RR_Velbert/guns/logs/$2.log; shift 2
for kv in "$@"; do export "$kv"; done
EXE=UnrealEditor-Win64-DebugGame-Cmd.exe; [ "$EDITOR" = dev ] && EXE=UnrealEditor-Cmd.exe
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" $R/RTS_Survival.uproject -run=pythonscript -script="$S" -unattended -nosplash -NoLiveCoding -AllowCommandletRendering -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep -E "VELGUNS |PROBE|WALL_HOLES|LogPython: Error|Error saving|Error: .*VEL_" "$LOG" | cut -c1-320 | tail -n 100

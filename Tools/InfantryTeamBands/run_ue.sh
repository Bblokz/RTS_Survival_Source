#!/bin/bash
# run_ue.sh <script.py> <log name> [args]: runs one of these scripts headless (no graphics card).
P=D:/UE5Projects/RTS_Survival; S=$P/Source/Tools/InfantryTeamBands/$1; L=$P/Saved/InfantryTeamBands/$2.log; shift 2
"/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $P/RTS_Survival.uproject -run=pythonscript \
  "-script=$S $*" -unattended -nullrhi -nosplash -nop4 -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L > /dev/null 2>&1
echo "exit $?"; grep -a "ITB \|Traceback\|LogPython: Error" $L | tail -${TAIL:-15}

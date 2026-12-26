#!/bin/sh
# cmdlet_dev.sh <script.py> <logname> [args]: runs one vault script as a Development commandlet (it has the vault classes) behind the machine lock (kind ue, no graphics)
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
S=$1; LOG=$R/Saved/Warsaw/vault/$2.log; shift 2
E:/Python11/python.exe $R/Source/Tools/WarsawMap/run_locked.py ue vault --wait 120 -- E:/Python11/python.exe $R/Source/Tools/ParisMap/landmarks/gated_editor.py D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe $R/RTS_Survival.uproject -run=pythonscript "-script=$R/Source/Tools/WarsawMap/vault/$S $*" -unattended -nosplash -nullrhi -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG
echo "exit $?"

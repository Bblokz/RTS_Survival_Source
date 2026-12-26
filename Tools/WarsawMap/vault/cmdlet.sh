#!/bin/sh
# cmdlet.sh <script.py> <logname>: runs one vault script as a DebugGame commandlet behind the machine lock (kind ue, no graphics)
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
LOG=$R/Saved/Warsaw/vault/$2.log
E:/Python11/python.exe $R/Source/Tools/WarsawMap/run_locked.py ue vault --wait 120 --debuggame -- D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe $R/RTS_Survival.uproject -run=pythonscript -script=$R/Source/Tools/WarsawMap/vault/$1 -unattended -nosplash -nullrhi -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG
echo "exit $?"

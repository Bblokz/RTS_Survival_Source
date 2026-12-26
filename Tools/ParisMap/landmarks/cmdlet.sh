#!/bin/sh
# cmdlet.sh <script.py> <logname> [kind]: runs one landmarks script as a commandlet behind the machine lock
export MSYS_NO_PATHCONV=1
LOG=D:/UE5Projects/RTS_Survival/Saved/Paris/landmarks/$2.log
/e/Python11/python.exe D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/run_locked.py ue paris-landmarks --wait 90 --debuggame -- D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=pythonscript -script=D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/landmarks/$1 -unattended -nosplash -nullrhi -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit $?"

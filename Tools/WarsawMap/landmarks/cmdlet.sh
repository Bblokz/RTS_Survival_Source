#!/bin/sh
# cmdlet.sh <script.py> <logname>: runs one landmarks script as a DebugGame commandlet behind the machine lock (kind ue, no graphics)
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
LOG=$R/Saved/Warsaw/landmarks/$2.log
/e/Python11/python.exe $R/Source/Tools/WarsawMap/run_locked.py ue landmarks --wait 180 --debuggame -- D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe $R/RTS_Survival.uproject -run=pythonscript -script=$R/Source/Tools/WarsawMap/landmarks/$1 -unattended -nosplash -nullrhi -corelimit=4 -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep -aE "WLMB|Traceback|RuntimeError|AssertionError|LogPython: Error" $LOG | cut -c1-400 | tail -n 120

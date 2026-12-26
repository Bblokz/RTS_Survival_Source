#!/bin/sh
# sh cmdlet.sh <script.py> <logname> [wait minutes]: one python commandlet (DebugGame, no graphics) behind the machine lock
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; LOG=$R/Saved/Warsaw/escarpment/$2.log
python $R/Source/Tools/WarsawMap/run_locked.py ue escarpment --wait ${3:-120} --debuggame -- D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe $R/RTS_Survival.uproject -run=pythonscript -script=$R/Source/Tools/WarsawMap/escarpment/$1 -unattended -nosplash -nullrhi -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > $R/Saved/Warsaw/escarpment/$2_lock.log 2>&1
echo "exit $?"
grep -E "ESCB|Traceback|LogPython: Error|Error: " $LOG | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-420 | head -${4:-150}

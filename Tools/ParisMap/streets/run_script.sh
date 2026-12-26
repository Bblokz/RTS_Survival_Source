#!/bin/bash
# run_script.sh <script.py>: one Development commandlet through the lock tool; prints the last lines that matter.
export MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL='*'
S=D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/streets; L=D:/UE5Projects/RTS_Survival/Saved/Paris/streets/$(basename $1 .py).log
python D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/run_locked.py ue paris-streets --wait 60 -- \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject \
  -run=pythonscript -script=$S/$1 -unattended -nosplash -nullrhi -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L > /dev/null 2>&1
echo "exit $?"; grep -a "RESULT\|Traceback\|LogPython: Error\|streets_import:" $L | cut -c1-2500 | tail -40

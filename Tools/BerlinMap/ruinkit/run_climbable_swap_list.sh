#!/bin/sh
# Runs climbable_swap_list.py in a DebugGame commandlet (reads Ger_Berlin, saves nothing). Through ParisMap/run_locked.py ue <owner> --debuggame.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
LOG=$R/Saved/Berlin/climb/swap_list.log
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $R/RTS_Survival.uproject -run=pythonscript -script="$R/Source/Tools/BerlinMap/ruinkit/climbable_swap_list.py" -unattended -nosplash -nullrhi -NoSound -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit=$?"
grep -E "CLIMB_SWAP|LogPython: Error" $LOG | cut -c1-300 | tail -40

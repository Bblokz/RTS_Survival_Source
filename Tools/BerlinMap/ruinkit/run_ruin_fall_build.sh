#!/bin/sh
# Runs ruin_fall_build.py in a DebugGame commandlet. Call it through ParisMap/run_locked.py ue <owner> --debuggame.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
mkdir -p $R/Saved/Berlin/ruinfall
LOG=$R/Saved/Berlin/ruinfall/build.log
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $R/RTS_Survival.uproject -run=pythonscript -script="$R/Source/Tools/BerlinMap/ruinkit/ruin_fall_build.py" -unattended -nosplash -nullrhi -NoSound -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit=$?"
grep -E "RTS_WALL_SECTION_SETUP|BERLIN_FALL|LogPython: Error|Traceback|Error: " $LOG | cut -c1-300 | tail -70

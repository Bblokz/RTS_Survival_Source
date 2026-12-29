#!/bin/sh
# Runs climbable_ruin_build.py in a DebugGame commandlet. Call it through ParisMap/run_locked.py ue <owner> --debuggame.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
mkdir -p $R/Saved/Berlin/climb
LOG=$R/Saved/Berlin/climb/build_assets.log
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/${CLIMB_EXE:-UnrealEditor-Win64-DebugGame-Cmd.exe}" $R/RTS_Survival.uproject -run=pythonscript -script="$R/Source/Tools/BerlinMap/ruinkit/climbable_ruin_build.py" -unattended -nosplash -nullrhi -NoSound -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit=$?"
grep -E "RTS_WALL_SECTION_SETUP|RTS_WALL_BREACH_SETUP|BERLIN_CLIMB|LogPython: Error|Traceback|Error: " $LOG | cut -c1-330 | tail -120

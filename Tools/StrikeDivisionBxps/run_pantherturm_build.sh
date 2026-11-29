#!/bin/sh
# Headless asset build for the SD Experimental Units Factory Pantherturm on the DebugGame DLL (the enum value lives there).
# usage: run_pantherturm_build.sh [steps]   steps = assets,spawner,items (default assets); log Saved/Pantherturm/build.log
export MSYS_NO_PATHCONV=1
export PANTHERTURM_STEPS="${1:-assets}"
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=pythonscript \
  -script="D:/UE5Projects/RTS_Survival/Source/Tools/StrikeDivisionBxps/pantherturm_build.py" \
  -nullrhi -unattended -nosplash -DisablePlugins=Fab -NoLiveCoding \
  -abslog=D:/UE5Projects/RTS_Survival/Saved/Pantherturm/build_editor.log > /dev/null 2>&1
echo "exit $?"
grep -E "RTS_PANTHERTURM_BUILD|Error:" D:/UE5Projects/RTS_Survival/Saved/Pantherturm/build_editor.log | grep -v "LogUObjectGlobals" | tail -80

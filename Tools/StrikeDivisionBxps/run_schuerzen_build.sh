#!/bin/sh
# Headless asset build for the SD Medium Tank Factory Schuerzen rack on the DebugGame DLL (the enum value lives there).
# usage: run_schuerzen_build.sh [steps]   steps = assets,spawner,items (default assets); log Saved/SchuerzenRack/build.log
export MSYS_NO_PATHCONV=1
export SCHUERZEN_STEPS="${1:-assets}"
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=pythonscript \
  -script="D:/UE5Projects/RTS_Survival/Source/Tools/StrikeDivisionBxps/schuerzen_rack_build.py" \
  -nullrhi -unattended -nosplash -DisablePlugins=Fab -NoLiveCoding \
  -abslog=D:/UE5Projects/RTS_Survival/Saved/SchuerzenRack/build_editor.log > /dev/null 2>&1
echo "exit $?"
grep -E "RTS_SCHUERZEN_BUILD|Error:" D:/UE5Projects/RTS_Survival/Saved/SchuerzenRack/build_editor.log | grep -v "LogUObjectGlobals" | tail -80

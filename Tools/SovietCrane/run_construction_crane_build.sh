#!/bin/sh
# Headless asset build for the Soviet construction crane on the Development DLL (needs BTX_RusConstructionCrane).
# usage: run_construction_crane_build.sh [steps]   steps = meshes,bp (default both); log Saved/SovietCrane/build.log
export MSYS_NO_PATHCONV=1
export CONSTRUCTION_CRANE_STEPS="${1:-meshes,bp}"
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=pythonscript \
  -script="D:/UE5Projects/RTS_Survival/Source/Tools/SovietCrane/construction_crane_build.py" \
  -nullrhi -unattended -nosplash -DisablePlugins=Fab -NoLiveCoding \
  -abslog=D:/UE5Projects/RTS_Survival/Saved/SovietCrane/build_editor.log > /dev/null 2>&1
echo "exit $?"
grep -E "RTS_CONSTRUCTION_CRANE_BUILD|Error:" D:/UE5Projects/RTS_Survival/Saved/SovietCrane/build_editor.log | grep -v "LogUObjectGlobals" | tail -60

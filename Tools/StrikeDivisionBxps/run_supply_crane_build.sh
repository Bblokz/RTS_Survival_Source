#!/bin/sh
# Headless asset build for the SD supply crane on the Development DLL (BTX_GerSupplyCrane lives there).
# usage: run_supply_crane_build.sh [steps]   steps = assets,spawner,items,training (default all); log Saved/SupplyCrane/build.log
export MSYS_NO_PATHCONV=1
export SUPPLY_CRANE_STEPS="${1:-assets,spawner,items,training}"
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=pythonscript \
  -script="D:/UE5Projects/RTS_Survival/Source/Tools/StrikeDivisionBxps/supply_crane_build.py" \
  -nullrhi -unattended -nosplash -DisablePlugins=Fab -NoLiveCoding \
  -abslog=D:/UE5Projects/RTS_Survival/Saved/SupplyCrane/build_editor.log > /dev/null 2>&1
echo "exit $?"
grep -E "RTS_SUPPLY_CRANE_BUILD|Error:" D:/UE5Projects/RTS_Survival/Saved/SupplyCrane/build_editor.log | grep -v "LogUObjectGlobals" | tail -80

#!/bin/sh
# Headless asset build for the Soviet air drop field on the DebugGame DLL (needs BTX_RusAirDropField).
# usage: run_air_drop_field_build.sh [steps]   steps = da,bp (default both); log Saved/AirDropField/build.log
export MSYS_NO_PATHCONV=1
export AIR_DROP_FIELD_STEPS="${1:-da,bp}"
mkdir -p D:/UE5Projects/RTS_Survival/Saved/AirDropField
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=pythonscript \
  -script="D:/UE5Projects/RTS_Survival/Source/Tools/AirDropField/air_drop_field_build.py" \
  -nullrhi -unattended -nosplash -DisablePlugins=Fab -NoLiveCoding \
  -abslog=D:/UE5Projects/RTS_Survival/Saved/AirDropField/build_editor.log > /dev/null 2>&1
echo "exit $?"
grep -E "RTS_AIR_DROP_FIELD_BUILD|Error:" D:/UE5Projects/RTS_Survival/Saved/AirDropField/build_editor.log | grep -v "LogUObjectGlobals" | tail -70

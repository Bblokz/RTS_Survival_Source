#!/bin/sh
# Headless creation of DA_SkirmishHarvesterEscorts on the DebugGame DLL (needs USkirmishHarvesterEscortData).
# usage: run_harvester_escort_data_build.sh   (HARVESTER_ESCORT_OVERWRITE_LISTS=1 to rewrite the lists)
export MSYS_NO_PATHCONV=1
mkdir -p D:/UE5Projects/RTS_Survival/Saved/SkirmishAI
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=pythonscript \
  -script="D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishAI/HarvesterEscort/harvester_escort_data_build.py" \
  -nullrhi -unattended -nosplash -DisablePlugins=Fab -NoLiveCoding \
  -abslog=D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/harvester_escort_editor.log > /dev/null 2>&1
echo "exit $?"
grep -E "RTS_HARVESTER_ESCORT_BUILD|Error:" D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/harvester_escort_editor.log | grep -v "LogUObjectGlobals" | tail -40

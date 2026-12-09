#!/bin/sh
# Headless asset build for the Soviet Cold Mortar on the DebugGame DLL (needs BTX_RusColdMortar).
# usage: run_cold_mortar_build.sh [steps]   steps = meshes,bp (default both); log Saved/ColdMortar/build.log
export MSYS_NO_PATHCONV=1
export COLD_MORTAR_STEPS="${1:-meshes,bp}"
mkdir -p D:/UE5Projects/RTS_Survival/Saved/ColdMortar
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=pythonscript \
  -script="D:/UE5Projects/RTS_Survival/Source/Tools/ColdMortar/cold_mortar_build.py" \
  -nullrhi -unattended -nosplash -DisablePlugins=Fab -NoLiveCoding \
  -abslog=D:/UE5Projects/RTS_Survival/Saved/ColdMortar/build_editor.log > /dev/null 2>&1
echo "exit $?"
grep -E "RTS_COLD_MORTAR_BUILD|Error:" D:/UE5Projects/RTS_Survival/Saved/ColdMortar/build_editor.log | grep -v "LogUObjectGlobals" | tail -70

#!/bin/sh
# Run one RadixiteVTOL python script in a throwaway headless Development editor.
# usage: run_vtol_py.sh <script.py> [extra env exported by caller]   log: Saved/RadixiteVTOL/<script>_editor.log
export MSYS_NO_PATHCONV=1
S="$1"; N=$(basename "$S" .py)
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/${VTOL_EDITOR:-UnrealEditor-Cmd.exe}" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=pythonscript \
  -script="D:/UE5Projects/RTS_Survival/Source/Tools/RadixiteVTOL/$S" \
  -nullrhi -unattended -nosplash -DisablePlugins=Fab -NoLiveCoding \
  -abslog=D:/UE5Projects/RTS_Survival/Saved/RadixiteVTOL/${N}_editor.log > /dev/null 2>&1
echo "exit $?"
grep -E "Error|Traceback|RTS_VTOL" D:/UE5Projects/RTS_Survival/Saved/RadixiteVTOL/${N}_editor.log | grep -v "LogUObjectGlobals\|LogLinker" | tail -30

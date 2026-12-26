#!/bin/bash
# run_cmdlet.sh <script.py> <log name> [render]   asset or read-only commandlet, no map saved. "render": may compile materials. DebugGame; WARSAW_DEV=1: Development.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
EXE=UnrealEditor-Win64-DebugGame-Cmd.exe; CFG=--debuggame; [ -n "$WARSAW_DEV" ] && { EXE=UnrealEditor-Cmd.exe; CFG=""; }
RHI=-nullrhi; [ "$3" = render ] && RHI=-AllowCommandletRendering
python $R/Source/Tools/WarsawMap/run_locked.py ue terrain $CFG -- \
 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" $R/RTS_Survival.uproject \
 -run=pythonscript -script="$1" -unattended -nosplash $RHI -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate \
 -abslog=$R/Saved/Warsaw/terrain/logs/$2.log > $R/Saved/Warsaw/terrain/logs/$2.lock.log 2>&1
echo exit $?
grep -E "WARSAW_|PARIS_|Error: |Traceback|Fatal" $R/Saved/Warsaw/terrain/logs/$2.log | tail -${LINES_OUT:-60} | cut -c1-400
grep -A3 "Failed to compile Material" $R/Saved/Warsaw/terrain/logs/$2.log | head -8 | cut -c1-300

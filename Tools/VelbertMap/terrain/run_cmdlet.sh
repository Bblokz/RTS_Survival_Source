#!/bin/bash
# run_cmdlet.sh <script.py> <log name> [render]   asset or read-only commandlet, no map saved. "render": may compile materials. DebugGame; VELBERT_DEV=1: Development.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; L=V:/RR_Velbert/terrain/logs
EXE=UnrealEditor-Win64-DebugGame-Cmd.exe; CFG=--debuggame; [ -n "$VELBERT_DEV" ] && { EXE=UnrealEditor-Cmd.exe; CFG=""; }
RHI=-nullrhi; [ "$3" = render ] && RHI=-AllowCommandletRendering
python $R/Source/Tools/VelbertMap/run_locked.py ue vel-terrain $CFG -- \
 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" $R/RTS_Survival.uproject \
 -run=pythonscript -script="$(cygpath -m "$1")" -unattended -nosplash $RHI -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate \
 -abslog=$L/$2.log > $L/$2.lock.log 2>&1
echo exit $?
grep -E "VELBERT_|Error: |Traceback|Fatal|Error saving" $L/$2.log | tail -${LINES_OUT:-60} | cut -c1-400
grep -A3 "Failed to compile Material" $L/$2.log | head -8 | cut -c1-300

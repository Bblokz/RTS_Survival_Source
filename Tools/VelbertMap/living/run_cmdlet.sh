#!/bin/bash
# run_cmdlet.sh <script.py> <log name> [render]   asset or read-only commandlet of the living package (DebugGame), through the shared queue.
# "render": may compile materials. The log is written anew by each run.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; L=V:/RR_Velbert/living/logs
EXE=UnrealEditor-Win64-DebugGame-Cmd.exe; CFG=--debuggame; [ "$VEL_DEV" ] && { EXE=UnrealEditor-Cmd.exe; CFG=; }      # VEL_DEV=1: the Development editor
RHI=-nullrhi; [ "$3" = render ] && RHI=-AllowCommandletRendering
python $R/Source/Tools/VelbertMap/run_locked.py ue vel-living $CFG -- \
 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" $R/RTS_Survival.uproject \
 -run=pythonscript -script="$R/Source/Tools/VelbertMap/living/$1" -unattended -nosplash $RHI -NoSound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate \
 -abslog=$L/$2.log > $L/$2.lock.log 2>&1
echo "exit $?"
grep -E "VELLIV|LogPython: Error|Traceback|Fatal error|Error saving|Failed to compile Material" $L/$2.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | tail -${LINES_OUT:-60} | cut -c1-900

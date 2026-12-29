#!/bin/sh
# Runs one script of this folder in a headless DebugGame commandlet, through the lock tool.   bash run_ue.sh <script.py>
# DEV=1 bash run_ue.sh <script.py>: the Development editor. Only for read-only scripts.
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_Survival
LOG=V:/RR_Velbert/cinema/logs/${1%.py}.log
mkdir -p "$(dirname "$LOG")"
rm -f "$LOG"
FLAG=--debuggame EXE=UnrealEditor-Win64-DebugGame-Cmd.exe
[ -n "$DEV" ] && FLAG= EXE=UnrealEditor-Cmd.exe
python $ROOT/Source/Tools/VelbertMap/run_locked.py ue vel-cinema $FLAG --wait 600 -- \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" $ROOT/RTS_Survival.uproject \
  -run=pythonscript -script="$ROOT/Source/Tools/VelbertMap/cinema/$1" -unattended -nosplash -nullrhi -NoSound -NoLiveCoding \
  -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG
echo "exit=$? log=$LOG"
grep -E "VelbertCinema|LogPython: Error|Traceback" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | tail -40

#!/bin/sh
# Runs one script of this folder in a headless DebugGame commandlet, through the lock tool.   bash run_ue.sh <script.py>
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_Survival
LOG=$ROOT/Saved/Warsaw/cinema/logs/${1%.py}.log
mkdir -p "$(dirname "$LOG")"
rm -f "$LOG"
python $ROOT/Source/Tools/WarsawMap/run_locked.py ue cinema --debuggame -- \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $ROOT/RTS_Survival.uproject \
  -run=pythonscript -script="$ROOT/Source/Tools/WarsawMap/cinema/$1" -unattended -nosplash -nullrhi -NoSound -NoLiveCoding \
  -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG
echo "exit=$? log=$LOG"
grep -E "WarsawCinema|LogPython: Error|Traceback" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | tail -40

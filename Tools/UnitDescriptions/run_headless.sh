#!/bin/sh
# Runs one python file of this folder in a headless commandlet (no graphics card) through the machine's queue.
# usage: run_headless.sh <script.py> [dev]      dev = the Development editor, otherwise DebugGame
# UNITDESC_KIND=quiet runs it while no other queued job runs, for a save of a file that every game keeps open.
# UNITDESC_KIND=none runs it at once, for a script that already holds the quiet slot.
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_Survival
BIN=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64
LOG=$ROOT/Saved/UnitDescriptions/logs/$(basename "$1" .py).log
mkdir -p "$(dirname "$LOG")"; rm -f "$LOG"
# Placing widgets needs the UECP bridge, which lives in BpGeneratorUltimate.
OFF=Fab,BpGeneratorUltimate; case "$1" in place_*) OFF=Fab;; esac
EXE=$BIN/UnrealEditor-Win64-DebugGame-Cmd.exe; CFG=--debuggame
if [ "$2" = "dev" ]; then EXE=$BIN/UnrealEditor-Cmd.exe; CFG=; fi
QUEUE="python $ROOT/Source/Tools/ParisMap/run_locked.py ${UNITDESC_KIND:-ue} unit-descriptions $CFG --"
[ "$UNITDESC_KIND" = none ] && QUEUE=
$QUEUE "$EXE" $ROOT/RTS_Survival.uproject \
  -run=pythonscript -script="$ROOT/Source/Tools/UnitDescriptions/$1" -unattended -nosplash -nullrhi -NoSound -NoLiveCoding \
  -DisablePlugins=$OFF -abslog=$LOG > "$LOG.queue" 2>&1
echo "exit=$? log=$LOG"
grep -E "UNITDESC|LogPython: Error|Traceback" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | tail -80

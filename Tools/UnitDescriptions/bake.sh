#!/bin/sh
# Measures every unit for the description panels: spawns them on an empty test map without a graphics card and writes
# Saved/UnitDescriptions/bake.json.     usage: bake.sh [dev]
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_Survival
BIN=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64
OUT=$ROOT/Saved/UnitDescriptions/bake.json
LOG=$ROOT/Saved/UnitDescriptions/logs/bake.log
mkdir -p "$(dirname "$LOG")"; rm -f "$LOG" "$OUT"
EXE=$BIN/UnrealEditor-Win64-DebugGame-Cmd.exe; CFG=--debuggame
if [ "$1" = "dev" ]; then EXE=$BIN/UnrealEditor-Cmd.exe; CFG=; fi
python $ROOT/Source/Tools/ParisMap/run_locked.py ue unit-descriptions $CFG -- "$EXE" $ROOT/RTS_Survival.uproject \
  /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -game -UnitDescriptionBake=$OUT -unattended -nosplash -nullrhi -NoSound \
  -NoLiveCoding -benchmark -fps=30 -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > "$LOG.queue" 2>&1
echo "exit=$? log=$LOG"
grep "UNITDESC_BAKE" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | tail -40

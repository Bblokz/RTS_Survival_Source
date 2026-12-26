#!/bin/sh
# Photographs descriptions on the real HUD (graphics card).     usage: pictures.sh <list.txt> [width height] [dev]
# The list has one training option or expansion type per line; * in front = also after the weapon switch.
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_Survival
BIN=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64
W=${2:-1920}; H=${3:-1080}
LOG=$ROOT/Saved/UnitDescriptions/logs/pictures_$H.log
mkdir -p $ROOT/Saved/UnitDescriptions/pictures; rm -f "$LOG"
EXE=$BIN/UnrealEditor-Win64-DebugGame-Cmd.exe; CFG=--debuggame
if [ "$4" = "dev" ]; then EXE=$BIN/UnrealEditor-Cmd.exe; CFG=; fi
python $ROOT/Source/Tools/ParisMap/run_locked.py gpu unit-descriptions $CFG -- "$EXE" $ROOT/RTS_Survival.uproject \
  /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -game "-UnitDescriptionPictures=$1" -unattended -nosplash -NoSound -NoLiveCoding \
  -RenderOffscreen -windowed -ResX=$W -ResY=$H -ForceRes "-LogCmds=LogRTSUnitDescription Verbose" -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > "$LOG.queue" 2>&1
echo "exit=$? log=$LOG"
grep "UNITDESC_PIC\|LogRTSUnitDescription:" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | tail -400

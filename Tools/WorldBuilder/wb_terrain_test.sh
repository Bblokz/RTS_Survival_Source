#!/bin/sh
# Runs the terrain proof (UWorldBuilderTerrainTestSubsystem) on a template map and prints its log lines.
# Usage: wb_terrain_test.sh editor|packaged [template] [extra args]. Pictures go to Saved/WorldBuilder/shots/<mode>_<template>.
# "editor" is a quick check of the logic only; the proof that counts is "packaged" (no editor-only landscape data).
# WB_EXE=<name> runs another executable of the staged folder.
export MSYS_NO_PATHCONV=1
MODE=${1:?editor or packaged}; THEME=${2:-Highlands}; if [ $# -ge 2 ]; then shift 2; else shift $#; fi
ROOT=D:/UE5Projects/RTS_WorldBuilder
SHOTS=$ROOT/Saved/WorldBuilder/shots/${MODE}_$THEME
LOG=$ROOT/Saved/WorldBuilder/logs/terrain_${MODE}_$THEME.log
MAP="/Game/RTS_Survival/WorldBuilder/Maps/WB_Template_$THEME?game=/Script/RTS_Survival.WorldBuilderGameMode?bare"
mkdir -p "$SHOTS"; rm -f "${SHOTS:?}"/*.png "${LOG:?}"
ARGS="-RTSWorldBuilderTerrainTest -RTSWorldBuilderShots=$SHOTS -unattended -nosplash -nosound -RenderOffscreen -windowed -ResX=1600 -ResY=900 -abslog=$LOG"
if [ "$MODE" = packaged ]; then
  "D:/UE5Projects/RR_WorldBuilder/StagedBuilds/Windows/RTS_SurvivalWorldBuilder/Binaries/Win64/${WB_EXE:-RTS_SurvivalShippingMapTests-Win64-Shipping.exe}" "$MAP" $ARGS -UserDir=D:/UE5Projects/RR_WorldBuilder/user "$@" > /dev/null 2>&1
else
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $ROOT/RTS_SurvivalWorldBuilder.uproject "$MAP" -game $ARGS -DisablePlugins=Fab,BpGeneratorUltimate "$@" > /dev/null 2>&1
fi
echo "exit $?"
grep -o "RTS_WORLDBUILDER_TERRAIN_TEST.*" "$LOG"
grep -E "Fatal error|Assertion failed|Ensure condition|EvaluateRequired|SRV" "$LOG" | cut -c1-300 | head
ls "$SHOTS"

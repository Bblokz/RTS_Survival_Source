#!/bin/bash
# usage: game.sh <tag> <map package> <script> [seconds=600] [more options]
# Plays the mission headless and prints every RTS_WARSAW line. Script words: any "Warsaw" console word, plus Wait <seconds> and Quit.
# Example: game.sh cp /Game/.../Ger_WarschauFlat "Go Crossing;Wait 8;State;Quit"
cd /d/UE5Projects/RTS_Survival
R=D:/UE5Projects/RTS_Survival/Saved/Warsaw/mission/logs
TAG=$1; MAP=$2; SCRIPT=$3; LIMIT=${4:-600}; shift 4 2>/dev/null || shift $#
python Source/Tools/WarsawMap/mission/wait_mem.py 14
python Source/Tools/WarsawMap/run_locked.py ue warsaw-mission --wait 120 -- python Source/Tools/WarsawMap/mission/limit.py $LIMIT \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject \
  $MAP -game -unattended -nullrhi -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate "-WarsawScript=$SCRIPT" "$@" \
  -abslog=$R/game_$TAG.log > $R/game_$TAG.out 2>&1
echo "exit $?"
grep -a "RTS_WARSAW\|Fatal\|Assertion\|Ensure condition\|LogOutputDevice: Error\|Blueprint Runtime Error" $R/game_$TAG.log | cut -c1-600 > $R/game_$TAG.txt
wc -l < $R/game_$TAG.txt

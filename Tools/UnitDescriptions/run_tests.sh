#!/bin/sh
# Runs the automation tests RTS.UI.UnitDescription without a graphics card.     usage: run_tests.sh [dev]
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_Survival
BIN=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64
LOG=$ROOT/Saved/UnitDescriptions/logs/tests.log
rm -f "$LOG"
EXE=$BIN/UnrealEditor-Win64-DebugGame-Cmd.exe; CFG=--debuggame
if [ "$1" = "dev" ]; then EXE=$BIN/UnrealEditor-Cmd.exe; CFG=; fi
python $ROOT/Source/Tools/ParisMap/run_locked.py ue unit-descriptions $CFG -- "$EXE" $ROOT/RTS_Survival.uproject \
  -ExecCmds="Automation RunTests RTS.UI.UnitDescription+RTS.UI.TacticalIcon;Quit" -unattended -nosplash -nullrhi -NoSound -NoLiveCoding \
  -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > "$LOG.queue" 2>&1
echo "exit=$? log=$LOG"
grep -E "Test Completed|LogAutomationController: Error|Error: .*(Expected|UnitDesc)" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | tail -40

#!/bin/sh
# Runs the headless automation tests of the Purple Death (or another filter) in one of the shared Unreal slots.
# usage: tests.sh [filter] [log name]
FILTER="${1:-RTS.PurpleDeath}"; NAME="${2:-tests}"
LOG=D:/UE5Projects/RTS_Survival/Saved/Paris/death/$NAME.log
export MSYS_NO_PATHCONV=1
python D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/run_locked.py ue paris-death -- \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject \
  "-ExecCmds=Automation RunTests $FILTER; Quit" -unattended -nullrhi -nosplash -nosound -NoLiveCoding \
  -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep -E "LogAutomationController.*(Error|Result=|Warning)|LogAutomationController: .*(cells|front speed|state|cost)|Fatal" $LOG | sed 's/^\[[^]]*\]\[[^]]*\]//' | grep -v "SetAutoActivate" | cut -c1-300 | tail -80

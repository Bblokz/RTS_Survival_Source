#!/bin/sh
# Runs the headless tests of the Purple Death in the DebugGame editor, without the graphics card. usage: tests.sh [filter] [log name]
R=D:/UE5Projects/RTS_Survival; FILTER="${1:-RTS.PurpleDeath}"; LOG=$R/Saved/PurpleFaction/units/spines/${2:-tests}.log
export MSYS_NO_PATHCONV=1
python $R/Source/Tools/ParisMap/run_locked.py ue pd-spines --wait 300 --debuggame -- \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $R/RTS_Survival.uproject \
  "-ExecCmds=Automation RunTests $FILTER; Quit" -unattended -nullrhi -nosplash -nosound -NoLiveCoding \
  -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep -aE "LogAutomationController.*(Error|Result=)|PD_COST|damage beside|longest jump|Fatal" $LOG | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-300 | sort -u | tail -110

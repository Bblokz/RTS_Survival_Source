#!/bin/bash
# Tests on the DebugGame build without the graphics card.
#   run_tests.sh unit [filter]      automation tests, default RTS.PurpleDeath.Worms
#   run_tests.sh map [arguments]    -PDWormsTest on RTS_ToCopySmall, e.g. -PDWormsOnly=Ram
# Logs: Saved/PurpleFaction/units/worms/test_unit.log and test_map.log
R=D:/UE5Projects/RTS_Survival; OUT=$R/Saved/PurpleFaction/units/worms
if [ -z "$PDP_INSIDE" ]; then
  export PDP_INSIDE=1
  exec E:/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py ue pd-worms --wait 90 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" $R/Source/Tools/PurpleDeathUnits/worms/run_tests.sh "$@"
fi
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1
UE=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe
COMMON="-unattended -nosplash -nullrhi -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate"
KIND=$1; shift; LOG=$OUT/test_$KIND.log; rm -f $LOG
if [ $KIND = unit ]; then
  timeout 900 $UE $R/RTS_Survival.uproject "-ExecCmds=Automation RunTests ${1:-RTS.PurpleDeath.Worms}; Quit" $COMMON -abslog=$LOG > /dev/null 2>&1
  grep -aE "Test Completed|LogAutomationController: Error|Error: .*(Units|PD)|TEST COMPLETE" $LOG | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-300
else
  timeout 1500 $UE $R/RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -game -windowed -ResX=1280 -ResY=720 $COMMON -PDWormsTest "-LogCmds=LogPDSting Verbose, LogPDBurrower Verbose, LogPDLasher Verbose, LogPDReclaimer Verbose, LogPDWorm Verbose${MORELOG:+, $MORELOG}" "$@" -abslog=$LOG > /dev/null 2>&1
  echo "exit $?"
  grep -aE "PD_WORMS_TEST (CHECK|RESULT|SPAWNED|ROW)" $LOG | sed 's/^.*PD_WORMS_TEST //' | cut -c1-260
fi

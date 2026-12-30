#!/bin/bash
# Tests on the DebugGame build without the graphics card.
#   run_tests.sh unit [filter]      automation tests, default RTS.PurpleDeath.Units
#   run_tests.sh map [arguments]    -PDUnitsTest on RTS_ToCopySmall, e.g. -PDUnitsOnly=Ram -PDUnitsNoCover
#   run_tests.sh float [arguments]  -PDFloatTest on the same map: the Carrier with its pack
#   run_tests.sh reach [arguments]  -PDReachTest on the same map: distances of what has to touch, time to the first damage
# Logs: Saved/PurpleFaction/units/play/test_unit.log, test_map.log and test_float.log
R=D:/UE5Projects/RTS_Survival; OUT=$R/Saved/PurpleFaction/units/play
if [ -z "$PDP_INSIDE" ]; then
  export PDP_INSIDE=1
  exec E:/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py ue pd-units-play --wait 90 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" $R/Source/Tools/PurpleDeathUnits/play/run_tests.sh "$@"
fi
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1
UE=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe
COMMON="-unattended -nosplash -nullrhi -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate"
KIND=$1; shift; LOG=$OUT/test_$KIND.log; rm -f $LOG
if [ $KIND = unit ]; then
  timeout 900 $UE $R/RTS_Survival.uproject "-ExecCmds=Automation RunTests ${1:-RTS.PurpleDeath.Units}; Quit" $COMMON -abslog=$LOG > /dev/null 2>&1
  grep -aE "Test Completed|LogAutomationController: Error|Error: .*(Units|PD)|TEST COMPLETE" $LOG | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-300
else
  FLAG=-PDUnitsTest; [ $KIND = float ] && FLAG=-PDFloatTest; [ $KIND = reach ] && FLAG=-PDReachTest
  timeout 2700 $UE $R/RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -game -windowed -ResX=1280 -ResY=720 $COMMON $FLAG "-LogCmds=LogPDSting Verbose, LogPDLatcher Verbose" "$@" -abslog=$LOG > /dev/null 2>&1
  echo "exit $?"
  grep -aE "(PD_REACH_|PD_UNITS_TEST )(CHECK|RESULT|SPAWNED|LOSS|CLEARED|ARMOR|SHOT|WAY|GEO|COST)" $LOG | sed 's/^.*PD_UNITS_TEST //' | cut -c1-260
fi

#!/bin/sh
# Unit tests around the skirmish lobby, in two hidden editors at the same time. Prints failures and the counts.
# Usage: run_unit_tests.sh (through run_locked.py ue by itself)
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; O=$R/Saved/SkirmishLobby; mkdir -p $O
run() { # name, tests
  rm -f $O/unit_$1.log
  /e/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py ue skirmish-lobby -- \
    "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject \
    "-ExecCmds=Automation RunTests $2; Quit" "-TestExit=Automation Test Queue Empty" -unattended -nullrhi -nosplash -nosound -NoLiveCoding \
    -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$O/unit_$1.log > $O/unit_$1.txt 2>&1
}
run lobby "RTS.Skirmish.Lobby+RTS.Skirmish.Lan+RTS.Net.Lobby" &
run builder "RTS.WorldBuilder" &
wait
BAD=0
for N in lobby builder; do
  OK=$(grep -c "Test Completed. Result={Success}" $O/unit_$N.log); NOT=$(grep -c "Test Completed. Result={Fail}" $O/unit_$N.log)
  echo "$N: $OK passed, $NOT failed"
  grep -E "Test Completed. Result=\{Fail\}|LogAutomationController: Error|Fatal error|Assertion failed" $O/unit_$N.log | cut -c1-300 | head -25
  if [ "$NOT" != 0 ] || [ "$OK" = 0 ]; then BAD=1; fi
done
exit $BAD

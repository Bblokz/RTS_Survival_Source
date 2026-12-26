#!/bin/sh
# Runs unit tests without graphics. Usage: wb_unit_tests.sh [names joined with +]; prints how many passed and every failure.
# WB_EDITOR=-Win64-DebugGame runs the DebugGame editor. WB_SOUND=-deterministicaudio gives the tests a real mixer without loudspeakers.
# WB_LOG=name writes another log, for two runs side by side.
export MSYS_NO_PATHCONV=1
. "$(dirname "$0")/wb_wait_gap.sh"
TESTS=${1:-RTS.WorldBuilder+RTS.Net+RTS.Players+RTS.Coop+RTS.Economy}
ROOT=D:/UE5Projects/RTS_WorldBuilder
LOG=$ROOT/Saved/WorldBuilder/logs/${WB_LOG:-unit}.log
rm -f "$LOG"
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor${WB_EDITOR}-Cmd.exe" $ROOT/RTS_SurvivalWorldBuilder.uproject \
  -ExecCmds="Automation RunTests $TESTS; Quit" -unattended -nullrhi ${WB_SOUND:--nosound} -nosplash -NoLiveCoding \
  -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
echo "passed: $(grep -c 'Result={Success}' "$LOG")"
grep "Result={Fail" "$LOG" | cut -c1-250
grep -E "LogAutomationController: Error|Fatal error|Assertion failed" "$LOG" | cut -c1-300 | head -60
grep -q "Result={Success}" "$LOG" && ! grep -q "Result={Fail" "$LOG"

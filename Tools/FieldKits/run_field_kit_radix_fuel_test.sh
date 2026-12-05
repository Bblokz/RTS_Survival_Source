#!/usr/bin/env bash
# Runs UFieldKitRadixFuelTestSubsystem (-FieldKitRadixFuelValidate) on RTS_ToCopySmall: spawns every Radix Fuel
# Injection kit vehicle and variant plus controls, researches the kit, fires the ability on each and drives one Pz II F,
# Puma and Pz III J down a long lane to measure the real burst, overheat and after speeds. Takes the shared DebugGame
# lock for the run (waits for it). Usage: run_field_kit_radix_fuel_test.sh
set -u
PROJECT="D:/UE5Projects/RTS_Survival"
MAP="${MAP:-/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall}"
ENGINE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
LOG="$PROJECT/Saved/FieldKits/FieldKitRadixFuelTest.log"
LOCK="$PROJECT/Saved/AgentLocks/debuggame_build.lockdir"
LOCK_WAIT_SECONDS=1800

# An empty lock dir is not enough: a DebugGame editor can run without one. Wait for both; never kill anything.
debuggame_running() { tasklist 2>/dev/null | grep -qi "UnrealEditor-Win64-DebugGame"; }
waited=0
while true; do
  if mkdir "$LOCK" 2>/dev/null; then
    debuggame_running || break
    rmdir "$LOCK"
  fi
  if [ "$waited" -ge "$LOCK_WAIT_SECONDS" ]; then
    echo "debuggame lock or editor busy for ${LOCK_WAIT_SECONDS}s, giving up"; exit 3
  fi
  sleep 15; waited=$((waited + 15))
done
echo "radix fuel test $(date)" > "$LOCK/owner.txt"
trap 'rm -f "$LOCK/owner.txt"; rmdir "$LOCK" 2>/dev/null' EXIT

mkdir -p "$PROJECT/Saved/FieldKits"
MSYS_NO_PATHCONV=1 "$ENGINE" "$PROJECT/RTS_Survival.uproject" "$MAP" \
  -game -unattended -nosplash -nosound -nullrhi -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate \
  -FieldKitRadixFuelValidate -abslog="$LOG"
echo "exit=$? log=$LOG"
grep -E "RTS_RADIXFUEL_TEST (CHECK FAIL|RESULT|research|START|lane|settings|SPEED|kill)" "$LOG"

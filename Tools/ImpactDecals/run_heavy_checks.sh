#!/usr/bin/env bash
# Checks the giant craters (B-4 203 mm, bombs from 1000 kg) on the built DebugGame editor. Three real weapon runs plus
# the size check with pictures:
#   sizes      crater sizes and set per weapon, pictures in Saved/ImpactDecalBench/heavy/
#   b4         a crewed B-4 and a B-4 pit fire at the ground
#   pe8_1000   a Pe-8 drops 1000 kg bombs
#   pe8_3000   a Pe-8 drops its 3000 kg bomb (the carpet test itself reports FAIL: it wants four bombs and a tank hit)
# Usage: run_heavy_checks.sh [sizes|b4|pe8_1000|pe8_3000 ...]   (default: all, two at a time)
set -u
cd "$(dirname "$0")" || exit 1
ENGINE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
PROJECT="D:/UE5Projects/RTS_Survival"
LOGS="$PROJECT/Saved/Logs"

game() {   # <name> <map> <switches...>
  local name="$1" map="$2"; shift 2
  MSYS_NO_PATHCONV=1 timeout 900 "$ENGINE" "$PROJECT/RTS_Survival.uproject" "$map" -game -unattended -nosound -NullRHI \
    -benchmark -fps=60 -DisablePlugins=Fab,BpGeneratorUltimate "$@" -abslog="$LOGS/HeavyCraters_$name.log" >/dev/null 2>&1
  echo "== $name exit $?"
  grep -E "RTS_IMPACT_DECALS heavy|heavy decal material|TEST RESULT|CARPET_TEST (FAIL|SUMMARY)|check=FAIL|CHECK FAIL|Fatal error|Assertion failed" \
    "$LOGS/HeavyCraters_$name.log" | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-230 | head -30
}

check() {
  case "$1" in
    sizes) bash run_bench.sh heavy -ImpactDecalBenchHeavy -ImpactDecalBenchAt=16500,-22500 | grep -E "exit=|sizes|check|RESULT|Finish|finish|heavy" | cut -c1-330 ;;
    b4) game b4 /Game/RTS_Survival/Maps/TestCover/TestCover -B4HowitzerValidate ;;
    pe8_1000) game pe8_1000 /Game/RTS_Survival/Maps/UnitTests/UT_Nomadics -CarpetBombingValidate -CarpetBombingAbility=GA_HeavyCarpet_PE8_1000Gr ;;
    pe8_3000) game pe8_3000 /Game/RTS_Survival/Maps/UnitTests/UT_Nomadics -CarpetBombingValidate -CarpetBombingAbility=GA_HeavyCarpet_PE8_3000Gr ;;
    *) echo "unknown check $1" ;;
  esac
}

[ $# -eq 0 ] && set -- sizes b4 pe8_1000 pe8_3000
while [ $# -gt 0 ]; do
  check "$1" & shift
  [ $# -gt 0 ] && { check "$1" & shift; }
  wait
done

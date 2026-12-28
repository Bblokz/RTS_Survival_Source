#!/bin/bash
# course.sh [run label] [extra Unreal switches]
# CFG=DebugGame in front uses the DebugGame build (all scripts here); default is Development.
set -euo pipefail

# These launch helpers are shared by the other WheelFleet tests.
export MSYS_NO_PATHCONV=1
export PYTHONUTF8=1
ROOT=$(cygpath -am "$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd -P)")
WHEEL_TOOLS="$ROOT/Source/Tools/WheelFleet"
export CFG=${CFG:-Development}
ENGINE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe"
LOCK_CFG=()
if [ "$CFG" = DebugGame ]; then ENGINE="${ENGINE%.exe}-Win64-DebugGame.exe"; LOCK_CFG=(--debuggame); fi
COURSE_MAP=/Game/RTS_Survival/Maps/UnitTests/UT_RunningGear
PUMA=/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Puma
REGULAR="$PUMA/Ger_ArmoredCar_Puma.Ger_ArmoredCar_Puma_C"
TRIAL="$PUMA/SprungWheels/Ger_ArmoredCar_Puma_SprungWheels.Ger_ArmoredCar_Puma_SprungWheels_C"
LEGACY_BONES=W_L1+W_R1+W_L2+W_R2+W_L3+W_R3+W_L4+W_R4
GAME_FLAGS=(-game -unattended -nosound -nop4 -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate)
FIXED_FLAGS=(-benchmark -fps=30 '-dpcvars=t.MaxFPS=0,r.VSync=0')
RENDER_FLAGS=(-RenderOffscreen -ResX=1920 -ResY=1080 -windowed -ForceRes)
GAME_PID=
GUEST_PID=

stop_process() {
  if [ -n "$1" ]; then
    kill "$1" 2>/dev/null || true
    wait "$1" 2>/dev/null || true
  fi
}

setup_test() {
  local test=$1 lock=$2 script=$3
  shift 3
  cd "$ROOT"
  if [ "${1:-}" != --locked ]; then
    local label=${1:-puma}
    if [ "$#" -gt 0 ]; then shift; fi
    if [[ ! "$label" =~ ^[a-zA-Z0-9][a-zA-Z0-9_-]*$ ]]; then
      echo "Use a run label made of letters, numbers, underscores or hyphens." >&2
      exit 2
    fi
    exec python Source/Tools/ParisMap/run_locked.py "$lock" "wheels-$test-$label" --wait 60 ${LOCK_CFG[@]+"${LOCK_CFG[@]}"} -- \
      "$(cygpath -am "$BASH")" "$WHEEL_TOOLS/$script" --locked "$label" "$@"
  fi
  LABEL=$2
  OUTPUT="$ROOT/Saved/WheelFleet/runs/$LABEL/$test"
  mkdir -p -- "$(dirname -- "$OUTPUT")"
  mkdir -- "$OUTPUT" || { echo "Choose a new run label to keep the existing results at $OUTPUT." >&2; exit 2; }
  trap 'stop_process "$GUEST_PID"; stop_process "$GAME_PID"' EXIT
  trap 'exit 130' INT
  trap 'exit 143' TERM
}

class_path() {
  case "$1" in
    regular) printf '%s\n' "$REGULAR" ;;
    trial) printf '%s\n' "$TRIAL" ;;
    *) return 2 ;;
  esac
}

play() {
  local variant=$1 mode=$2 count=$3 log=$4 render=$5
  shift 5
  local -a render_flags=(-nullrhi)
  local -a wheel_flags=()
  if [ "$render" = gpu ]; then render_flags=("${RENDER_FLAGS[@]}"); fi
  if [ "$variant" = regular ] && [ "$mode" = course ]; then
    wheel_flags=("-RGWheelBones=$LEGACY_BONES" -RGWheelRadius=55.9)
  fi
  "$ENGINE" "$ROOT/RTS_Survival.uproject" "$COURSE_MAP" "${GAME_FLAGS[@]}" "${FIXED_FLAGS[@]}" "${render_flags[@]}" \
    -RunningGearTest "-RGMode=$mode" "-RGUnit=$(class_path "$variant")" "-RGCount=$count" \
    "${wheel_flags[@]}" "$@" "-abslog=$log" > /dev/null 2>&1 &
  GAME_PID=$!
}

wait_for_log() {
  local pattern=$1 log=$2 pid=$3 deadline=$((SECONDS + $4))
  while [ "$SECONDS" -lt "$deadline" ]; do
    if grep -qE "$pattern" "$log" 2>/dev/null; then return 0; fi
    if ! kill -0 "$pid" 2>/dev/null; then break; fi
    sleep 1
  done
  grep -qE "$pattern" "$log" 2>/dev/null
}

finish_game() {
  local log=$1 status=0
  wait "$GAME_PID" || status=$?
  GAME_PID=
  if [ "$status" -ne 0 ]; then
    echo "Game exited with status $status. See $log." >&2
    return "$status"
  fi
}

if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  setup_test course ue course.sh "$@"
  shift 2
  for variant in regular trial; do
    log="$OUTPUT/$variant.log"
    play "$variant" course 16 "$log" null "$@"
    finish_game "$log"
  done
  python "$WHEEL_TOOLS/summarize.py" "$LABEL" course
fi

#!/bin/bash
# build_fleet.sh <Gear>... : check the fleet, then build it in a locked Unreal slot.
set -euo pipefail
cd -- "$(dirname -- "$0")/../../.."
root=$(pwd -W)
tool=Source/Tools/WheelFleet

if (($# == 0)); then
    echo "Usage: build_fleet.sh <Gear>..." >&2
    exit 2
fi
declare -A seen=()
gears=()
for gear in "$@"; do
    if [[ ! $gear =~ ^[A-Za-z0-9_][A-Za-z0-9_-]*$ || ! -f $tool/gears/$gear/gear.json ]]; then
        echo "Unknown gear: $gear" >&2
        exit 2
    fi
    if [[ ! ${seen[$gear]+yes} ]]; then
        gears+=("$gear")
        seen[$gear]=yes
    fi
done

mkdir -p Saved/WheelFleet/logs
checks=$(mktemp -d Saved/WheelFleet/logs/.checks.XXXXXXXX)
trap 'rm -f -- "$checks"/*.txt; rmdir -- "$checks"' EXIT
check_lane() {
    local i gear failed=0
    for ((i=$1; i<${#gears[@]}; i+=3)); do
        gear=${gears[i]}
        python -B "$tool/check_wheels.py" "$gear" --no-pictures >"$checks/$gear.txt" 2>&1 || failed=1
    done
    return "$failed"
}
check_lane 0 & lane0=$!
check_lane 1 & lane1=$!
check_lane 2 & lane2=$!
failed=0
for lane in "$lane0" "$lane1" "$lane2"; do
    wait "$lane" || failed=1
done
for gear in "${gears[@]}"; do
    cat "$checks/$gear.txt"
done
if ((failed)); then
    echo "Wheel clearance check failed" >&2
    exit 1
fi

status=$(powershell -NoProfile -ExecutionPolicy Bypass -File Source/Tools/AgentEditor/status.ps1 | tr -d '\r')
printf '%s\n' "$status"
state=${status%%$'\n'*}
if [[ ${WHEEL_VERIFY:-0} != 1 && $state != AWAY && ! ( $state == WORKING && $status == *"It has no MCP:"* ) ]]; then
    echo "Editor status blocks the in-place build" >&2
    exit 75
fi

export WHEEL_GEARS="${gears[*]}"
export PYTHONDONTWRITEBYTECODE=1
mkdir -p Saved/RunningGear/logs
log="wheel_fleet_${gears[0]}_$(date +%Y%m%d_%H%M%S)_$$.log"
runner="$checks/runner.txt"
if ! python -B Source/Tools/ParisMap/run_locked.py ue running-gear --wait 60 -- \
    "C:/Program Files/Git/bin/bash.exe" Source/Tools/RunningGear/run_py.sh \
    Development "$root/$tool/build_fleet.py" "$log" >"$runner" 2>&1; then
    cat "$runner"
    exit 1
fi
raw="Saved/RunningGear/logs/$log"
if [[ -f $raw ]]; then
    grep -E 'ZZ (BUILT|FAILED) |LogPython: Error|Fatal error|Assertion failed' "$raw" || true
fi
echo "Log: $raw"
# run_py.sh prints Unreal's exit status and returns the status of its log filter.
if ! grep -qx 'exit 0' "$runner" || [[ ! -f $raw ]]; then
    cat "$runner"
    exit 1
fi
for gear in "${gears[@]}"; do
    if ! grep -q "ZZ BUILT $gear " "$raw" || grep -q "ZZ FAILED $gear " "$raw"; then
        echo "$gear did not build and verify successfully" >&2
        failed=1
    fi
done
exit "$failed"

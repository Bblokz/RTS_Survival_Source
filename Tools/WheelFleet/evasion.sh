#!/bin/bash
# evasion.sh [run label] [extra Unreal switches, e.g. -VehicleAvoidanceGoalsOnGround]
source "$(dirname -- "${BASH_SOURCE[0]}")/course.sh"
setup_test evasion ue evasion.sh "$@"
shift 2

site=0
for at in 0,0 -12000,-14000 0,25000 12000,-10000 -10000,6000 14000,8000; do
  site=$((site + 1))
  for variant in regular trial; do
    log="$OUTPUT/${variant}_$site.log"
    play "$variant" spawn 12 "$log" null "-RGAt=$at" -RGTurns -VehicleAvoidanceMeasure -VehicleAvoidanceDrive "$@"
    if ! wait_for_log 'RTS_VEHICLE_AVOIDANCE RESULT DONE' "$log" "$GAME_PID" 5400; then
      echo "Evasion did not finish. See $log." >&2
      exit 1
    fi
    # Spawn mode stays open after it reports the scenario result.
    stop_process "$GAME_PID"
    GAME_PID=
  done
done
python "$WHEEL_TOOLS/summarize.py" "$LABEL" evasion

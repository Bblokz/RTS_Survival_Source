#!/bin/bash
# perf.sh [label]: 512 Pumas on the Development build, three rounds in rotating order: regular with the old driving,
# regular with the new driving, sprung wheels with the new driving. Needs a quiet machine (lock "quiet").
source "$(dirname -- "${BASH_SOURCE[0]}")/../WheelFleet/course.sh"
if [ "${1:-}" != --locked ]; then
  exec python "$ROOT/Source/Tools/ParisMap/run_locked.py" quiet "smooth-perf-${1:-perf}" --wait 60 -- "$(cygpath -am "$BASH")" "$ROOT/Source/Tools/SmoothDriving/perf.sh" --locked "${1:-perf}"
fi
cd "$ROOT"; OUTPUT="$ROOT/Saved/SmoothDrive/runs/perf_$2"; mkdir -p "$OUTPUT"
trap 'stop_process "$GAME_PID"' EXIT
sets=("regular 0" "regular 127" "trial 127")
for round in 1 2 3; do for i in 0 1 2; do
  set -- ${sets[$(((i + round - 1) % 3))]}
  play "$1" perf 512 "$OUTPUT/$1_$2_$round.log" gpu "-ini:Engine:[ConsoleVariables]:RTS.SmoothDriving=$2"
  finish_game "$OUTPUT/$1_$2_$round.log"
done; done
grep -E "perf view" "$OUTPUT"/*.log | sed -E 's/.*perf_[^/]*\///' | cut -c1-400

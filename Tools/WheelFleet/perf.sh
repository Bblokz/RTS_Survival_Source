#!/bin/bash
# perf.sh [run label] [extra Unreal switches]
source "$(dirname -- "${BASH_SOURCE[0]}")/course.sh"
setup_test perf quiet perf.sh "$@"
shift 2

for round in 1 2 3; do
  order=(regular trial)
  if [ "$round" = 2 ]; then order=(trial regular); fi
  for variant in "${order[@]}"; do
    log="$OUTPUT/${variant}_$round.log"
    play "$variant" perf 512 "$log" gpu "$@"
    finish_game "$log"
  done
done
python "$WHEEL_TOOLS/summarize.py" "$LABEL" perf

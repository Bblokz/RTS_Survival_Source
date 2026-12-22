#!/bin/sh
# Runs every single-player test of the world builder in the packaged game and prints the results.
# The builder test goes first, because it saves the maps that the others play; the rest run side by side while the
# graphics card has room. Usage: wb_packaged_all.sh [most MiB of graphics memory in use before a test starts] [minutes to wait for that]
cd "$(dirname "$0")" || exit 1
ROOM=${1:-6000}; MINUTES=${2:-90}
LOGS=../../../Saved/WorldBuilder/logs
KEEP="FAILED|RESULT|^exit|still full|Fatal|Assertion"
JOBS=""; NAMES=""
start() { # name, command...
  NAME=$1; shift
  if ! sh wb_when_gpu_free.sh "$ROOM" "$MINUTES" true > /dev/null; then echo "== $NAME: graphics card still full"; return 1; fi
  "$@" > "$LOGS/run_packaged_$NAME.txt" 2>&1 & JOBS="$JOBS $!"; NAMES="$NAMES $NAME"
}
finish() {
  # shellcheck disable=SC2086
  wait $JOBS
  for NAME in $NAMES; do echo "== $NAME"; grep -E "$KEEP" "$LOGS/run_packaged_$NAME.txt" | cut -c1-300; done
  JOBS=""; NAMES=""
}
# A game takes most of its graphics memory in this time, so the next one sees what is left.
SETTLE=40
start builder sh wb_test.sh packaged builder Highlands; finish
if ! grep -q "RESULT PASS" "$LOGS/run_packaged_builder.txt"; then echo "the builder test failed: the other tests have no fresh maps"; exit 1; fi
for TEST in menu play mission lose; do start $TEST sh wb_test.sh packaged $TEST Highlands; sleep $SETTLE; done
for THEME in Highlands Desert RuinedCity Winter Marshland; do start terrain_$THEME sh wb_terrain_test.sh packaged $THEME; sleep $SETTLE; done
finish

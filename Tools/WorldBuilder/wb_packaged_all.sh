#!/bin/sh
# Runs every single-player test of the world builder in the packaged game, one after the other, and prints the results.
# Usage: wb_packaged_all.sh [most MiB of graphics memory in use before a test starts] [minutes to wait for that]
cd "$(dirname "$0")" || exit 1
ROOM=${1:-6000}; MINUTES=${2:-90}
KEEP="FAILED|RESULT|^exit|still full|Fatal|Assertion"
run() { echo "== $*"; sh wb_when_gpu_free.sh "$ROOM" "$MINUTES" "$@" | grep -E "$KEEP" | cut -c1-300; }
run sh wb_test.sh packaged menu
run sh wb_test.sh packaged builder Highlands
run sh wb_test.sh packaged play Highlands
run sh wb_test.sh packaged mission Highlands
for THEME in Highlands Desert RuinedCity Winter Marshland; do run sh wb_terrain_test.sh packaged $THEME; done

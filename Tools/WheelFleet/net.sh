#!/bin/bash
# net.sh [run label] [extra Unreal switches]
source "$(dirname -- "${BASH_SOURCE[0]}")/course.sh"
setup_test net ue net.sh "$@"
shift 2

protocol=$(sed -nE 's/.*CurrentProtocolVersion *= *([0-9]+);.*/\1/p' \
  Source/RTS_Survival/Game/Net/State/RTSNetMoveEntry.h)
if [[ ! "$protocol" =~ ^[0-9]+$ ]]; then
  echo "Could not read the network protocol version." >&2
  exit 1
fi

for variant in regular trial; do
  run_id=$(python -c 'import uuid; print(uuid.uuid4().hex)')
  host_log="$OUTPUT/${variant}_host.log"
  guest_log="$OUTPUT/${variant}_guest.log"
  shared=(-RTSMatch -M3Case=Standard -FixedSeed -NoTimeouts -multihome=127.0.0.1
    -nullrhi '-dpcvars=t.MaxFPS=60' -NetSmokeSeconds=90 -NetSmokeSampleDivisor=64
    -NetSmokeStartTimeout=240 "-NetSmokeRunId=$run_id" -RunningGearNetTest
    "-RGUnit=$(class_path "$variant")" -RGCount=6)

  # Let the OS choose a free port so another test can host a match at the same time.
  "$ENGINE" "$ROOT/RTS_Survival.uproject" "$COURSE_MAP?listen?game=/Script/RTS_Survival.RTSMatchGameMode" \
    "${GAME_FLAGS[@]}" "${shared[@]}" "$@" -port=0 -NetSmokeHost "-abslog=$host_log" > /dev/null 2>&1 &
  GAME_PID=$!
  if ! wait_for_log 'IpNetDriver listening on port [1-9][0-9]*' "$host_log" "$GAME_PID" 240; then
    echo "Host did not start listening. See $host_log." >&2
    exit 1
  fi
  port=$(sed -nE 's/.*IpNetDriver listening on port ([0-9]+).*/\1/p' "$host_log" | tail -n 1)

  "$ENGINE" "$ROOT/RTS_Survival.uproject" "127.0.0.1:$port?RTSRun=$run_id?RTSProtocol=$protocol" \
    "${GAME_FLAGS[@]}" "${shared[@]}" "$@" -NetSmokeClient "-abslog=$guest_log" > /dev/null 2>&1 &
  GUEST_PID=$!
  if ! wait_for_log 'RTS_NET_SMOKE RESULT (PASS|FAIL)' "$guest_log" "$GUEST_PID" 420 ||
     ! wait_for_log 'RTS_NET_SMOKE RESULT (PASS|FAIL)' "$host_log" "$GAME_PID" 60; then
    echo "Network smoke did not finish. See $host_log and $guest_log." >&2
    exit 1
  fi
  # A completed FAIL still belongs in the comparison. The logs carry the result.
  wait "$GUEST_PID" || true
  GUEST_PID=
  wait "$GAME_PID" || true
  GAME_PID=
done
python "$WHEEL_TOOLS/summarize.py" "$LABEL" net

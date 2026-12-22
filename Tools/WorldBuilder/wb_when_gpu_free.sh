#!/bin/sh
# Waits until the graphics card has room for another game (other sessions run games too), then runs the command.
# Usage: wb_when_gpu_free.sh <most MiB in use> <minutes to wait> command...
MOST=$1; TRIES=$(($2 * 6)); shift 2
while [ "$(nvidia-smi --query-gpu=memory.used --format=csv,noheader,nounits)" -ge "$MOST" ]; do
  TRIES=$((TRIES - 1)); if [ $TRIES -le 0 ]; then echo "graphics card still full"; exit 9; fi
  sleep 10
done
echo "started $(date +%H:%M:%S)"
"$@"

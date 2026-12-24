#!/bin/bash
# Waits (max 40 min) until no co-op/baseline game runs and the card has room, then renders.
for i in $(seq 1 160); do
  busy=$(powershell -NoProfile -c "@(Get-CimInstance Win32_Process -Filter \"Name like 'Unreal%'\" | Where-Object { \$_.CommandLine -match ' -game ' }).Count" | tr -d '\r')
  gpu=$(nvidia-smi --query-gpu=memory.used --format=csv,noheader,nounits)
  if [ "$busy" = "0" ] && [ "$gpu" -lt 6000 ]; then echo "free after $i checks (gpu $gpu MiB)"; bash "$(dirname "$0")/render.sh" "$1"; python "$(dirname "$0")/contact.py"; exit 0; fi
  sleep 15
done
echo "still busy: games=$busy gpu=$gpu, not rendered"; exit 2

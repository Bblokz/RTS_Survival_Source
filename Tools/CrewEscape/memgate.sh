#!/bin/bash
# Usage: memgate.sh <min free commit GB> [max wait seconds=1800] -> exits 0 once that much commit is free, 1 on timeout.
# Headless editors die at load with "paging file is too small" (GetLastError=1455) when other sessions' compiles and
# editors have used up the system commit limit.
NEED=${1:-25}; MAX=${2:-1800}; WAITED=0
while true; do
  FREE=$(powershell -NoProfile -Command "[math]::Floor((Get-CimInstance Win32_OperatingSystem).FreeVirtualMemory/1MB)")
  [ "$FREE" -ge "$NEED" ] && { echo "memgate: ${FREE} GB free"; exit 0; }
  [ "$WAITED" -ge "$MAX" ] && { echo "memgate: timed out at ${FREE} GB free"; exit 1; }
  sleep 20; WAITED=$((WAITED + 20))
done

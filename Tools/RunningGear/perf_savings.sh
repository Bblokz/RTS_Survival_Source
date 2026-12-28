#!/bin/bash
# perf_savings.sh : three rounds of 512 regular / live without savings / live with savings, order turned every round. Quiet lock. Give round numbers to repeat only those.
cd D:/UE5Projects/RTS_Survival; B="C:/Program Files/Git/bin/bash.exe"; G=Source/Tools/RunningGear/run_game.sh
orders=("regular before after" "before after regular" "after regular before")
for r in ${@:-1 2 3}; do
  for w in $(seq 40); do c=$(powershell -NoProfile -Command '(Get-CimInstance Win32_Processor).LoadPercentage' | tr -d "\r"); [ "${c:-99}" -lt 15 ] && break; sleep 15; done # another program would spoil the round
  echo "== round $r $(date +%H:%M:%S) cpu $(powershell -NoProfile -Command '(Get-CimInstance Win32_Processor).LoadPercentage')% gpu $(nvidia-smi --query-gpu=utilization.gpu --format=csv,noheader)"
  for u in ${orders[$((r-1))]}; do
    k=live; v=RTS.LiveTracks.PoseSavings=1; [ $u = regular ] && k=regular; [ $u = before ] && v=RTS.LiveTracks.PoseSavings=0
    echo "-- $u"; CVARS=$v "$B" $G Development gpu round_${u}_$r $k perf 512 | grep -E "exit|perf view|Fatal|Assertion"
  done
done

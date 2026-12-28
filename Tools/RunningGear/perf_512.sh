#!/bin/bash
# perf_512.sh <round 1|2|3|dump> : 512 regular Tigers and 512 live-track Tigers, one game after the other.
# Run each round as: run_locked.py quiet running-gear -- bash.exe Source/Tools/RunningGear/perf_512.sh <round>
cd D:/UE5Projects/RTS_Survival
G=Source/Tools/RunningGear/run_game.sh
C="C:/Program Files/Git/bin/bash.exe"
order="regular live"; [ "$1" = 2 ] && order="live regular"
extra=""; [ "$1" = dump ] && extra="-RGStatDump"
echo "== round $1 $(date +%H:%M:%S) gpu: $(nvidia-smi --query-gpu=memory.used,utilization.gpu,temperature.gpu --format=csv,noheader) cpu: $(powershell -NoProfile -Command '(Get-CimInstance Win32_Processor).LoadPercentage')%"
for u in $order; do
  "$C" $G Development gpu perf_${u}_$1 $u perf 512 $extra | grep -E "exit|perf view|RESULT|Fatal|spawned"
done

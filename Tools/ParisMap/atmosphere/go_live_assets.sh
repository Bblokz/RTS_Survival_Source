#!/bin/bash
# go_live_assets.sh   builds and saves the 8 live files of the fog and the ruin smoke, and only believes it when all 8 are really written.
# Any run on any copy of the Paris map holds these files; then it waits and tries again.  Does not touch the map.
export MSYS_NO_PATHCONV=1
A=D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/atmosphere; L=D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/logs
for n in 1 2 3 4 5 6; do
  echo "try $n, $(date +%H:%M:%S)"; python $A/files_free.py 90 || continue
  LINES_MAX=60 bash $A/run_cmdlet.sh $A/atmo_build.py golive "golive only=fog,systems systems=Shell,Heavy,Wisp" > $L/golive_build.txt
  GOOD=$(grep "ATM_BUILD saved .*ParisAtmo_\(Fog\|Smoulder\).* True" $L/golive_build.txt | awk '{print $(NF-1)}' | sort -u | wc -l); BAD=$(grep -c "ATM_BUILD saved .* False\|Traceback\|LogPython: Error\|Fatal" $L/golive_build.txt)
  echo "saved $GOOD of 8, failures $BAD, $(date +%H:%M:%S)"
  [ "$GOOD" = 8 ] && [ "$BAD" = 0 ] && grep -q "PARATMO DONE" $L/golive_build.txt && { echo "ASSETS OK"; exit 0; }
  sleep 20
done
echo "STOP: the assets are not complete"; exit 1

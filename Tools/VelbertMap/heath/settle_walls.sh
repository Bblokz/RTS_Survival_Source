#!/bin/sh
# settle_walls.sh: repeats the wall import until no file was held by another process, then verifies in a fresh process
D=/d/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath
for i in 1 2 3 4 5 6 7 8; do
  sh $D/cmdlet.sh ue_walls.py walls_b$i 110 40 | grep -a "HEATH\|exit\|Traceback\|Error saving" | cut -c1-250
  n=$(python -c "import json;print(len(json.load(open('V:/RR_Velbert/heath/walls_ue.json'))['left']))")
  echo "round $i left $n"
  [ "$n" = 0 ] && break
  sleep 90
done
sh $D/cmdlet.sh ue_verify.py verify_b 110 40 | cut -c1-400
echo SETTLED

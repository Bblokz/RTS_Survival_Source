#!/bin/sh
# settle.sh: repeats the wall import until no file was held by another process (at most 6 times), then the spruces
D=/d/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath
for i in 1 2 3 4 5 6; do
  sh $D/cmdlet.sh ue_walls.py walls$i 110 40 | grep -a "HEATH\|exit\|Traceback\|Error" | cut -c1-250
  n=$(python -c "import json;print(len(json.load(open('V:/RR_Velbert/heath/walls_ue.json'))['left']))")
  echo "round $i left $n"
  [ "$n" = 0 ] && break
  sleep 90
done
sh $D/cmdlet.sh ue_survivors.py survivors 110 20 | cut -c1-250
echo SETTLED

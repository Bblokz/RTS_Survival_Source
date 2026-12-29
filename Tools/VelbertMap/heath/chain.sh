#!/bin/bash
# chain.sh: plant colours in, then own pictures and the lip check on a copy of the map
D=/d/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath
for i in 1 2 3 4 5 6; do
  sh $D/cmdlet.sh ue_walls.py colour$i 110 40 | grep -a "HEATH\|exit\|Traceback\|Error saving" | cut -c1-250
  n=$(python -c "import json;print(len(json.load(open('V:/RR_Velbert/heath/walls_ue.json'))['left']))")
  echo "colour round $i left $n"; [ "$n" = 0 ] && break; sleep 60
done
[ "$n" = 0 ] || { echo "CHAIN stopped: files held"; exit 1; }
grep -q "HEATH PROBLEM" V:/RR_Velbert/heath/logs/colour$i.log && { echo "CHAIN stopped: import problem"; exit 1; }
bash $D/look.sh ${1:-u2} req_who.py req_pics.py
echo CHAIN-END

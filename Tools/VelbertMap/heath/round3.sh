#!/bin/bash
# round3.sh: the new rim pieces, then caps, plants and wall levels until no file was held
D=/d/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath
for i in 1 2 3 4 5 6 7 8; do
  sh $D/cmdlet.sh ue_walls.py colour$i 110 40 | grep -a "HEATH\|exit\|Traceback\|Error" | cut -c1-250
  n=$(python -c "import json;print(len(json.load(open('V:/RR_Velbert/heath/walls_ue.json'))['left']))")
  echo "round $i left $n"; grep -a "HEATH PROBLEM" V:/RR_Velbert/heath/logs/colour$i.log | grep -vq " save \| not written " && { echo "R3 stopped: import problem"; exit 1; }
  [ "$n" = 0 ] && break; sleep 60
done
echo R3-END

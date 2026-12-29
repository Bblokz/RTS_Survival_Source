#!/bin/bash
# install7.sh: round 7 into the live folder. ONLY inside the window that main opens for heath. Changes three live files (MI_VEL_Cap, MI_VEL_Wall6A, MI_VEL_Wall6B); all else has new names.
cd /d/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath; O=/v/RR_Velbert/heath; L=$O/logs
grep -qi heath /v/RR_Velbert/locks/install_window.txt 2>/dev/null || { echo "no window for heath"; exit 1; }
U=$O/undo_r7; M=/d/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Velbert/Heath/Materials
if [ ! -d $U ]; then mkdir -p $U && cp -p $M/MI_VEL_Cap.uasset $M/MI_VEL_Wall6A.uasset $M/MI_VEL_Wall6B.uasset $O/placement.json $U/ || { echo "no undo copy, nothing changed"; exit 1; }; fi
for i in 1 2 3; do
  HEATH7=live DEV=1 sh cmdlet.sh heath7_ue.py r7_live 60 60 > $L/imp7_live.out 2>&1
  grep -a "HEATH R7\|PROBLEM\|Error saving" $L/imp7_live.out | cut -c1-300
  grep -aq "LEFT 0 " $L/imp7_live.out && break; sleep 30
done
grep -aq "LEFT 0 .*problems 0" $L/imp7_live.out || { echo "import incomplete, placement.json unchanged"; exit 1; }
HEATH7=live DEV=1 sh cmdlet.sh prove7.py prove7_live 60 20 | grep -a "PROVE7\|exit" | cut -c1-600
python -c "import json,sys; sys.exit(len(json.load(open('V:/RR_Velbert/heath/prove7_live.json'))['bad']))" || { echo "proof failed, placement.json unchanged"; exit 1; }
cp $O/placement.json $O/placement_r6_live.json && cp $O/placement_r7.json $O/placement.json && md5sum $O/placement.json $O/placement_r7.json
echo "installed $(date +%H:%M:%S)"

#!/bin/bash
# install8.sh: round 8 into the live folder. ONLY inside the window that main opens for heath. Same names as before: 4 broom meshes, 3 crusts, 3 oaks (material slot only); new MI_VEL_Broom, MI_VEL_Oak. placement.json and the map are not touched.
cd /d/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath; O=/v/RR_Velbert/heath; L=$O/logs; U=$O/undo_r8
M=/d/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Velbert/Heath/Meshes
grep -qi heath /v/RR_Velbert/locks/install_window.txt 2>/dev/null || { echo "no window for heath"; exit 1; }
[ -f $O/pick8.json ] || { echo "pick8.json is missing: no strength chosen"; exit 1; }
F="SM_VEL_Veg_Broom_A SM_VEL_Veg_Broom_B SM_VEL_Veg_Broom_Young SM_VEL_Veg_Broom_Crushed SM_VEL_RadCrust_a SM_VEL_RadCrust_b SM_VEL_RadCrust_c SM_VEL_Tree_Oak_a SM_VEL_Tree_Oak_b SM_VEL_Tree_Oak_c"
if [ ! -d $U ]; then
  mkdir -p $U.tmp; for f in $F; do cp -p $M/$f.uasset $U.tmp/ || { echo "no undo copy, nothing changed"; exit 1; }; done; mv $U.tmp $U
fi
for i in 1 2 3; do
  for f in $F; do python -c "open(r'D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Velbert/Heath/Meshes/$f.uasset','r+b').close()" 2>/dev/null || { echo "HELD $f, waiting a minute"; sleep 60; break; }; done
  HEATH8=live DEV=1 sh cmdlet.sh heath8_ue.py r8_live 60 60 > $L/imp8_live.out 2>&1
  grep -a "HEATH R8\|PROBLEM\|Error saving" $L/imp8_live.out | cut -c1-300
  grep -aq "LEFT 0 " $L/imp8_live.out && break; sleep 60
done
grep -aq "LEFT 0 .*problems 0" $L/imp8_live.out || { echo "import incomplete: run again, or copy $U back"; exit 1; }
rm -f $O/prove8_live.json
HEATH8=live DEV=1 sh cmdlet.sh prove8.py prove8_live 60 20 | grep -a "PROVE8\|exit" | cut -c1-600
python -c "import json,sys; sys.exit(len(json.load(open('V:/RR_Velbert/heath/prove8_live.json'))['bad']) > 0)" || { echo "proof failed: copy $U back"; exit 1; }
echo "installed $(date +%H:%M:%S)"

#!/bin/sh
# Ground decals and duckboards of the start camp: build, then the proof in a new process that they block no tile of the build radius. CLOTH=1: the camp's texture set first.
#   python ../run_locked.py ue vel-village --debuggame -- sh camp_ground.sh          afterwards: python camp_place.py --live puts the group into placement.json
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/village; L=V:/RR_Velbert/village/logs
if [ -n "$CLOTH" ]; then
  STEPS=camp sh cmd.sh vel_build.py cloth -nullrhi
  grep -q "VEL_VIL done.* 0 errors" $L/cloth.log || exit 3
  grep -q "Error saving" $L/cloth.log && exit 6
fi
STEPS=build sh cmd.sh camp_ground_ue.py ground -nullrhi
grep -q "VEL_VIL_GROUND done, 0 errors" $L/ground.log || exit 4
grep -q "Error saving" $L/ground.log && exit 6
STEPS=test sh cmd.sh camp_ground_ue.py ground_test -nullrhi
grep -q "VEL_VIL_GROUND done, 0 errors" $L/ground_test.log || exit 5
echo ALL_GOOD

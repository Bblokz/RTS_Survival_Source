#!/bin/sh
# Only in the installation window: repaired milestone over the live mesh, then the comparison in a new process.
#   DEV=1 python ../run_locked.py ue vel-village -- sh milestone_fix.sh
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/village; L=V:/RR_Velbert/village/logs
MODE=live sh cmd.sh milestone_fix.py stone_live -nullrhi
grep -q "VEL_VIL_STONE live.* 0 errors" $L/stone_live.log || exit 4
grep -q "Error saving" $L/stone_live.log && exit 6
MODE=verify sh cmd.sh milestone_fix.py stone_verify -nullrhi
grep -q "VEL_VIL_STONE verify.* 0 errors" $L/stone_verify.log || exit 5
echo STONE_GOOD

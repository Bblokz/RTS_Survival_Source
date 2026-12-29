#!/bin/sh
# The pieces of the start camp: texture set Camp, meshes, Blueprints (new names only), the check of everything in a new process, then crush and shell-hole test of all small pieces.
#   python ../run_locked.py ue vel-village --debuggame -- sh build_camp.sh
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/village; L=V:/RR_Velbert/village/logs
STEPS=camp,mesh,props ONLY=${ONLY:-CampTent_A+CampTent_B+CampTent_C+CampTent_D+CampFuel+CampDugout+CampStores+CampWash} sh cmd.sh vel_build.py camp -nullrhi
grep -q "VEL_VIL HELD" $L/camp.log && exit 3
grep -q "VEL_VIL done.* 0 errors" $L/camp.log || exit 4
STEPS=check sh cmd.sh vel_build.py check5 -nullrhi
grep -q "VEL_VIL done.* 0 errors" $L/check5.log || exit 5
NEW=1 NO_FALL=1 sh vel_test.sh

#!/bin/sh
# Rebuild without textures, check in a new process, test. Stops before it changes anything when one of our files is held (exit 3).
#   python ../run_locked.py ue vel-village --debuggame -- sh build_all.sh
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/village
python -B held.py || exit 3
STEPS=mat,mesh,remnants,houses,props sh cmd.sh vel_build.py build3 -nullrhi
grep -q "VEL_VIL HELD" V:/RR_Velbert/village/logs/build3.log && exit 3
grep -q "VEL_VIL done.* 0 errors" V:/RR_Velbert/village/logs/build3.log || exit 4
STEPS=check sh cmd.sh vel_build.py check3 -nullrhi
grep -q "VEL_VIL done.* 0 errors" V:/RR_Velbert/village/logs/check3.log || exit 5
sh vel_test.sh

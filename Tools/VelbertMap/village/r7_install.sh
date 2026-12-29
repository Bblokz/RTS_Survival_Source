#!/bin/sh
# Round 7, only in the installation window: lists, then the six new pieces in the live folder, then the comparison in a new process. Nothing existing is changed in Unreal. About 4 minutes.
#   DEV=1 python ../run_locked.py ue vel-village -- sh r7_install.sh        ends with R7_GOOD
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/village; L=V:/RR_Velbert/village/logs; export DEV=1
K=Tall_GableSlate+Tall_GableBarn+Tall_Strut+Tall_PowerMast+Tall_Stack+Signpost_Camp
python held.py --window || { echo "no window for vel-village, nothing done"; exit 3; }
python r7_lists.py --check || exit 7
sh cmd.sh vel_build.py r7_live -nullrhi STEPS=mesh,props ONLY=$K
grep -q "VEL_VIL done: .* 0 errors" $L/r7_live.log || exit 4
grep -q "Error saving" $L/r7_live.log && exit 6
sh cmd.sh vel_build.py r7_verify -nullrhi STEPS=verify,droptrial ONLY=$K
grep -q "VEL_VIL done: .* 0 errors" $L/r7_verify.log || exit 5
python r7_lists.py || exit 7                       # last: the importer of terrain leaves a package out when one of its classes is missing
echo R7_GOOD

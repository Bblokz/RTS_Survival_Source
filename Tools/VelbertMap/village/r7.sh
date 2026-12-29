#!/bin/sh
# r7.sh trial|pics : round 7 pieces in the trial folder Village/TrialR7 and the pictures on a scratch copy of the map (names in $2)
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/village; export DEV=1
K=Tall_GableSlate+Tall_GableBarn+Tall_Strut+Tall_PowerMast+Tall_Stack+Signpost_Camp
case $1 in
 trial) python ../run_locked.py ue vel-village --wait 60 -- sh cmd.sh vel_build.py r7_trial -nullrhi TRIAL=TrialR7 STEPS=mesh,props ONLY=$K &&
   python ../run_locked.py ue vel-village --wait 60 -- sh cmd.sh vel_build.py r7_trial_verify -nullrhi TRIAL=TrialR7 STEPS=verify ONLY=$K;;
 grid) python ../run_locked.py ue vel-village --wait 60 -- sh cmd.sh camp_ground_ue.py r7_grid -nullrhi STEPS=test,start;;
 pics) R7=1 python ../run_locked.py gpu vel-village --wait 90 -- sh vel_pics.sh $2;;
esac

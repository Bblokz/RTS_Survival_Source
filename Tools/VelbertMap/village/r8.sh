#!/bin/sh
# r8.sh trial|pics|before : round 8 in the trial folder Village/TrialR8. The trial first builds the pieces as they were (before_r8) and then the new ones over them: the same overwriting as in the live folder, where a slot changes from House to Wood
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/village; export DEV=1
K=CampTent_A+CampTent_B+CampTent_C+CampTent_D+CampFuel+CampStores+CampDugout+CampWash+HayWaggon+LineRepair+Signpost_Camp+Tall_GableBarn
case $1 in
 trial) python ../run_locked.py ue vel-village --wait 60 -- sh cmd.sh vel_build.py r8_trial_old -nullrhi TRIAL=TrialR8 STEPS=mesh,props ONLY=$K FBXDIR=V:/RR_Velbert/village/before_r8/FBX/ &&
   python ../run_locked.py ue vel-village --wait 60 -- sh cmd.sh vel_build.py r8_trial -nullrhi TRIAL=TrialR8 STEPS=wood,mesh,props ONLY=$K &&
   python ../run_locked.py ue vel-village --wait 60 -- sh cmd.sh vel_build.py r8_trial_verify -nullrhi TRIAL=TrialR8 STEPS=verify ONLY=$K;;
 pics) R8=1 python ../run_locked.py gpu vel-village --wait 90 -- sh vel_pics.sh $2;;
esac

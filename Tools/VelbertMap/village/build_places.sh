#!/bin/sh
# The pieces of the small places only: writes no file that the open map holds. Then the check of everything in a new process and the crush test of the new pieces.
#   python ../run_locked.py ue vel-village --debuggame -- sh build_places.sh
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/village; L=V:/RR_Velbert/village/logs
STEPS=mesh,props ONLY=${ONLY:-LineRepair+StoveCart+HandLamp+Shrine+Kiln+HayWaggon+HayBarn+Trough+ShepherdHut+LogPile+SawPlace+BurntLorry+LorryLoad+HeadFrame+Flags_Path_A+Flags_Path_B+Flags_Yard+Wires_North} sh cmd.sh vel_build.py places -nullrhi
grep -q "VEL_VIL HELD" $L/places.log && exit 3
grep -q "VEL_VIL done.* 0 errors" $L/places.log || exit 4
STEPS=check sh cmd.sh vel_build.py check4 -nullrhi
grep -q "VEL_VIL done.* 0 errors" $L/check4.log || exit 5
NEW=1 NO_FALL=1 sh vel_test.sh

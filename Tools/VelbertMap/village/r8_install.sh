#!/bin/sh
# Round 8, only in the installation window: the wood set and 12 pieces over the live ones, then the comparison with the trial in a new process. The lists do not change, so nothing has to be imported again. About 5 minutes.
#   DEV=1 python ../run_locked.py ue vel-village -- sh r8_install.sh        ends with R8_GOOD; any other end puts the old files back by itself
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/village; L=V:/RR_Velbert/village/logs; export DEV=1
A=D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Velbert/Village; O=V:/RR_Velbert/village/before_r8/uasset
P="CampTent_A CampTent_B CampTent_C CampTent_D CampFuel CampStores CampDugout CampWash HayWaggon LineRepair Signpost_Camp Tall_GableBarn"; K=$(echo $P | tr ' ' +)
python held.py --window || { echo "no window for vel-village, nothing done"; exit 3; }
[ -f V:/RR_Velbert/village/test/r8_trial.json ] || { echo "no facts of the trial, nothing done"; exit 7; }
( cd V:/RR_Velbert && md5sum -c --quiet village/test/r8_source.md5 ) || { echo "textures or models are not the tested ones, nothing done"; exit 7; }
[ -d $O ] && { echo "$O exists: an earlier run, look first"; exit 8; }
mkdir -p $O/Meshes $O/Blueprints
for k in $P; do cp $A/Meshes/SM_VEL_$k.uasset $O/Meshes/ && cp $A/Blueprints/BP_VEL_$k.uasset $O/Blueprints/ || { echo "backup failed, nothing done"; rm -r $O; exit 8; }; done
back() { echo "R8 FAILED: $1"; cp $O/Meshes/*.uasset $A/Meshes/ && cp $O/Blueprints/*.uasset $A/Blueprints/ && echo "the 24 old files are back; the wood set may stay, nothing names it" && mv $O ${O}_failed; exit 4; }
sh cmd.sh vel_build.py r8_live -nullrhi STEPS=wood,mesh,props ONLY=$K
grep -q "VEL_VIL HELD" $L/r8_live.log && back "an editor has our files open"
grep -q "VEL_VIL done: .* 12 Blueprints, 0 errors" $L/r8_live.log || back "build"
grep -q "Error saving" $L/r8_live.log && back "not saved"
sh cmd.sh vel_build.py r8_verify -nullrhi STEPS=verify ONLY=$K
grep -q "VEL_VIL done: 12 meshes, .* 0 errors" $L/r8_verify.log || back "live is not the trial"
sh cmd.sh vel_build.py r8_drop -nullrhi STEPS=droptrial | tail -2        # tidying only: no reason to go back
echo R8_GOOD

#!/bin/bash
# special_all.sh <old|new> [tests...] : the existing map tests of special vehicles, three at a time; prints one block per test.
cd D:/UE5Projects/RTS_Survival; W=$1; shift
T=("$@"); [ ${#T[@]} = 0 ] && T=(digin mount ramp bridge fold_AssaultDoors fold_Haubitze fold_RoadBolt fold_Sturmtor folding mast_adler mast_horch tow_nebel trailer)
lane() { for ((i = $1; i < ${#T[@]}; i += 3)); do python Source/Tools/ParisMap/run_locked.py ue running-gear --wait 30 -- "C:/Program Files/Git/bin/bash.exe" \
  Source/Tools/TrackFleet/special.sh $W ${T[i]} > Saved/TrackFleet/logs/sp_${W}_${T[i]}.txt 2>&1; done; }
lane 0 & lane 1 & lane 2 & wait
for t in "${T[@]}"; do grep -v run_locked Saved/TrackFleet/logs/sp_${W}_$t.txt | cut -c1-230; done

#!/bin/bash
# Import of the bird sizes inside a "quiet" job that already holds every slot, so without run_locked.py. Prints BIRDS OK or the fault.
export MSYS_NO_PATHCONV=1 WAR_LCT_HELD_MIN=0.7
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/WarsawMap/livingcity; LG=$R/Saved/Warsaw/livingcity/logs
run() { rm -f "$LG/$2.log"; timeout -k 5 $4 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject -run=pythonscript -script="$T/$1 $3" -unattended -nosplash -nullrhi -NoSound -NoLiveCoding -DisablePlugins=Fab -abslog=$LG/$2.log > /dev/null 2>&1; echo "$2 exit=$?"; }
date +%T
run build.py gap_air "steps=air" 95
grep -a "WARLCT ERROR\|WARLCT DONE" $LG/gap_air.log | cut -c1-300
grep -aq "WARLCT DONE \['air'\] errors: 0" $LG/gap_air.log || { echo "BIRDS FAULT import"; exit 1; }
run birds_check.py gap_check "" 75
grep -a "BIRDS OK\|BIRDS FAULT\|WARLCT ERROR" $LG/gap_check.log | cut -c1-300 | grep . || { echo "BIRDS FAULT no read-back"; exit 1; }
date +%T

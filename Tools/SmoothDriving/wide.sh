#!/bin/bash
# wide.sh <label>: evasion at six places, old (0) against new (255), one build; three games at a time.
cd /d/UE5Projects/RTS_Survival; export MSYS_NO_PATHCONV=1; O=D:/UE5Projects/RTS_Survival/Saved/SmoothDrive/runs/wide_$1; mkdir -p $O
B=/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle; A=$B/Ger_ArmoredCar/Puma
E="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe"
one(){ local n=$1 u=$2 at=$3 s=$4 l=$O/$1_$5_$4.log
 python Source/Tools/ParisMap/run_locked.py ue wide-$n-$5-$s --wait 90 --debuggame -- "C:/Program Files/Git/bin/bash.exe" -c "\"$E\" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/UT_RunningGear -game -unattended -nosound -nop4 -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -benchmark -fps=30 -nullrhi -RunningGearTest -RGMode=spawn -RGUnit=$u -RGCount=12 -RGAt=$at -RGTurns -VehicleAvoidanceMeasure -VehicleAvoidanceDrive -ini:Engine:[ConsoleVariables]:RTS.SmoothDriving=$s -abslog=$l >/dev/null 2>&1 & p=\$!; for i in \$(seq 900); do grep -q 'AVOIDANCE RESULT DONE' $l 2>/dev/null && break; kill -0 \$p 2>/dev/null || break; sleep 1; done; kill \$p" >> $O/locks.txt 2>&1; }
job(){ while read n u at s k; do one $n $u $at $s $k; done; }
k=0; : > $O/jobs
for at in 0,0 -12000,-14000 0,25000 12000,-10000 -10000,6000 14000,8000; do k=$((k+1)); for s in 0 255; do
 echo "tiger $B/Ger_Heavy/Tiger/Ger_Vehicle_TigerE.Ger_Vehicle_TigerE_C $at $s $k"; echo "puma $A/Ger_ArmoredCar_Puma.Ger_ArmoredCar_Puma_C $at $s $k"; done
 echo "trial $A/SprungWheels/Ger_ArmoredCar_Puma_SprungWheels.Ger_ArmoredCar_Puma_SprungWheels_C $at 255 $k"; done > $O/jobs
for w in 0 1 2; do awk "NR%3==$w" $O/jobs | job & done; wait
grep -c "RESULT DONE" $O/*.log

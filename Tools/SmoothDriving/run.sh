#!/bin/bash
# run.sh <label> : steering traces of one build, six headless runs, three at a time (DebugGame).
cd /d/UE5Projects/RTS_Survival; export MSYS_NO_PATHCONV=1; L=$1; O=D:/UE5Projects/RTS_Survival/Saved/SmoothDrive/runs/$L; mkdir -p $O
B=/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle; A=$B/Ger_ArmoredCar
HT=$A/Sdkfz-250/Ger_ArmoredCar_Sdkfz250.Ger_ArmoredCar_Sdkfz250_C+$A/Sdkfz251_Transport/Variants/Medic/Ger_ArmoredCar_251_Medic.Ger_ArmoredCar_251_Medic_C+$A/Sdkfz7_Flak/Ger_Vehicle_Sdkfz7Flak.Ger_Vehicle_Sdkfz7Flak_C
MIX=$HT+$A/Puma/Ger_ArmoredCar_Puma.Ger_ArmoredCar_Puma_C+$B/Ger_Light/Panzer38T/Ger_Vehicle_Panzer38T.Ger_Vehicle_Panzer38T_C+$B/Ger_Heavy/Tiger/Ger_Vehicle_TigerE.Ger_Vehicle_TigerE_C
E="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe"
one(){ # name units count place extra
  local n=$1 u=$2 c=$3 at=$4; shift 4
  python Source/Tools/ParisMap/run_locked.py ue smooth-$L-$n --wait 90 --debuggame -- "C:/Program Files/Git/bin/bash.exe" -c \
  "\"$E\" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/UT_RunningGear -game -unattended -nosound -nop4 -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -benchmark -fps=30 -nullrhi -RunningGearTest -RGMode=spawn -RGUnit=$u -RGCount=$c -RGAt=$at -VehicleAvoidanceMeasure -VehicleAvoidanceDrive -VehicleSteeringTrace -ini:Engine:[ConsoleVariables]:RTS.SmoothDriving=${SMOOTH:-127} $* -abslog=$O/$n.log >/dev/null 2>&1 & p=\$!; for i in \$(seq 1200); do grep -q 'RESULT DONE' $O/$n.log 2>/dev/null && break; kill -0 \$p 2>/dev/null || break; sleep 1; done; kill \$p" >> $O/locks.txt 2>&1
  echo "$n: $(grep -c RTS_STEER $O/$n.log) samples, $(grep -c 'RESULT DONE' $O/$n.log) done"; }
one alone_half $HT 3 0,25000 -VehicleAvoidanceRoam=240 -VehicleAvoidanceRoamRadius=7000 -VehicleAvoidanceBlocks &
one alone_mix $MIX 6 -10000,6000 -VehicleAvoidanceRoam=240 -VehicleAvoidanceRoamRadius=8000 -VehicleAvoidanceBlocks &
one crowd_half $HT 12 0,25000 -VehicleAvoidanceRoam=180 -VehicleAvoidanceRoamRadius=5000 -VehicleAvoidanceBlocks &
one crowd_mix $MIX 18 -10000,6000 -VehicleAvoidanceRoam=180 -VehicleAvoidanceRoamRadius=5000 &
one orders_half $HT 12 0,0 &
one orders_mix $MIX 12 14000,8000 &
wait

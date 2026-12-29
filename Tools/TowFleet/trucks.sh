#!/bin/bash
# trucks.sh <evasion|perf> <label> [Squad_X] : what towing does to the truck. evasion: 12 SdKfz 250s that cross each other at three places;
# perf: 128 of them on the hills. Both without a gun, with the old sway and with the carriage physics. No graphics card.
export MSYS_NO_PATHCONV=1; TEST=$1; LABEL=$2; SQUAD=${3:-Squad_Rus_53K_45MM}
P=${TOW_PROJECT:-V:/RR_TowBuild}; D=$P/Saved/Tow/${TEST}_$LABEL; mkdir -p $D; cd $P
E=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe
U=/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Sdkfz-250/Ger_ArmoredCar_Sdkfz250.Ger_ArmoredCar_Sdkfz250_C
play() { # name physics args
  N=$1; PH=$2; shift 2; G=(); [ $PH != none ] && G=(-TowGunWatch "-TowGunHang=$SQUAD")
  $E $P/RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/UT_RunningGear -game -unattended -nosound -nop4 -nosplash -nullrhi -NoLiveCoding \
    -DisablePlugins=Fab,BpGeneratorUltimate -benchmark -fps=30 "-dpcvars=t.MaxFPS=0,r.VSync=0,RTS.TowPhysics=${PH/none/1}" -RunningGearTest \
    "-RGUnit=$U" "${G[@]}" "$@" -abslog=$D/$N.log > /dev/null 2>&1 & PID=$!; }
if [ $TEST = evasion ]; then
  n=0; for at in 0,0 -12000,-14000 14000,8000; do n=$((n+1)); for v in none 0 1; do
    play ${v}_$n $v -RGMode=spawn -RGCount=12 -RGAt=$at -RGTurns -VehicleAvoidanceMeasure -VehicleAvoidanceDrive
    for i in $(seq 1500); do grep -q "RTS_VEHICLE_AVOIDANCE RESULT DONE" $D/${v}_$n.log 2>/dev/null && break; kill -0 $PID 2>/dev/null || break; sleep 1; done
    kill $PID 2>/dev/null; wait $PID 2>/dev/null; echo "== gun $v place $n"; [ $v = none ] || echo "guns on the hook: $(grep -h "RTS_TOW_WATCH side" $D/${v}_$n.log | grep -oE "t=[0-9]+" | sort | uniq -c | sort -n | tail -1)"; grep -hE "RTS_VEHICLE_AVOIDANCE (SUMMARY|TOTAL|RESULT)" $D/${v}_$n.log | sed 's/.*AVOIDANCE //' | cut -c1-400; done; done
else for r in 1 2; do for v in none 0 1; do play ${v}_$r $v -RGMode=perf -RGCount=128; wait $PID
    echo "== gun $v round $r"; [ $v = none ] || echo "guns on the hook: $(grep -h "RTS_TOW_WATCH side" $D/${v}_$r.log | grep -oE "t=[0-9]+" | sort | uniq -c | sort -n | tail -1)"; grep -hE "RTS_RUNNING_GEAR (perf|frames|PERF|cost|RESULT)" $D/${v}_$r.log | cut -c30-400 | tail -4; done; done; fi

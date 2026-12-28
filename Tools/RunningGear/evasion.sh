#!/bin/bash
# Evasion scenario for both Tigers at six places on the test map: five in the hills, the third on flat ground.
# evasion.sh <log prefix> [extra switches]: `evade` as a player orders it (all places at the height of the middle), or
# `evadeground -VehicleAvoidanceGoalsOnGround` with every place on the ground.
cd D:/UE5Projects/RTS_Survival
P=${1:-evade}; shift
n=0
for at in 0,0 -12000,-14000 0,25000 12000,-10000 -10000,6000 14000,8000; do
  n=$((n+1))
  for u in regular live; do
    "C:/Program Files/Git/bin/bash.exe" Source/Tools/RunningGear/run_game.sh Development null ${P}_${u}_$n $u spawn 12 -RGAt=$at -RGTurns -VehicleAvoidanceMeasure -VehicleAvoidanceDrive "$@" > /dev/null
    echo "== $u at $at"
    grep -E "RTS_VEHICLE_AVOIDANCE (GOALS|RESULT|miss)|Fatal error" Saved/RunningGear/logs/${P}_${u}_$n.log | sed -E 's/^\[[^]]*\]\[ *[0-9]+\][A-Za-z]*: Display: RTS_VEHICLE_AVOIDANCE //' | cut -c1-330
  done
done

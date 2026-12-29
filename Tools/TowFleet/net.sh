#!/bin/bash
# net.sh <label> <squad[,squad]> : a host and a guest on the hills of UT_RunningGear; six SdKfz 250s with a gun on the hook.
# Starts the games itself: run_net_smoke.ps1 joins with a fixed protocol number.
export MSYS_NO_PATHCONV=1
R=${TOW_PROJECT:-V:/RR_TowBuild}; cd $R; T=/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger
U=${TRUCK:-/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Sdkfz-250/Ger_ArmoredCar_Sdkfz250.Ger_ArmoredCar_Sdkfz250_C}
RENDER="-nullrhi"; [ "$3" = gpu ] && RENDER="-RenderOffscreen -ResX=1920 -ResY=1080 -windowed -ForceRes"
D=$R/Saved/Multiplayer/tow_net_$1; mkdir -p $D; rm -f $D/host.log $D/client.log
RUN=$(python -c "import uuid; print(uuid.uuid4().hex)")
PROTOCOL=$(grep -rhoE "CurrentProtocolVersion *= *[0-9]+" Source/RTS_Survival/Game/Net/State/*.h | grep -oE "[0-9]+" | head -1)
EXE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe"
SHARED="-game -RTSMatch -M3Case=Standard -FixedSeed -unattended -nosound -nosplash -nop4 -NoTimeouts -multihome=127.0.0.1
  -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -NetSmokeSeconds=${SECONDS_RUN:-90} -NetSmokeSampleDivisor=64 -NetSmokeRunId=$RUN
  -dpcvars=t.MaxFPS=60,RTS.TowPhysics.Trace=${TRACE:-0} -RunningGearNetTest -RGUnit=$U -RGCount=6 -TowGunWatch -TowGunHang=$2 -NetSmokeStartTimeout=240"
wait_for() { for i in $(seq $3); do grep -qE "$1" $2 2>/dev/null && return 0; kill -0 $4 2>/dev/null || return 1; sleep 1; done; return 1; }
"$EXE" $R/RTS_Survival.uproject "/Game/RTS_Survival/Maps/UnitTests/UT_RunningGear?listen?game=/Script/RTS_Survival.RTSMatchGameMode" \
  $SHARED -nullrhi -port=0 -NetSmokeHost -NetSmokeStartTimeout=240 -abslog=$D/host.log > /dev/null 2>&1 &
HOST=$!
if ! wait_for "IpNetDriver listening on port [1-9]" $D/host.log 240 $HOST; then echo "the host did not listen"; kill $HOST 2>/dev/null; exit 1; fi
PORT=$(grep -oE "IpNetDriver listening on port [0-9]+" $D/host.log | tail -1 | grep -oE "[0-9]+$")
"$EXE" $R/RTS_Survival.uproject "127.0.0.1:$PORT?RTSRun=$RUN?RTSProtocol=$PROTOCOL" \
  $SHARED $RENDER -NetSmokeClient -NetSmokeStartTimeout=240 -abslog=$D/client.log ${GUEST:-} > /dev/null 2>&1 &
GUEST_GAME=$!
# Do not wait for minutes on a match that never starts.
if wait_for "RTS_RUNNING_GEAR net spawned" $D/host.log 150 $HOST; then
  wait_for "NetworkFailure|side=guest" $D/client.log 60 $GUEST_GAME
  for i in $(seq 180); do kill -0 $HOST 2>/dev/null || kill -0 $GUEST_GAME 2>/dev/null || break; sleep 1; done
else
  echo "the match did not start: $(grep -hE 'NetworkFailure|check=Refusal' $D/client.log $D/host.log | head -2 | cut -c1-300)"
fi
kill $HOST $GUEST_GAME 2>/dev/null; wait 2>/dev/null
grep -hE "Fatal error|Assertion failed|Ensure condition" $D/host.log $D/client.log | sort | uniq -c | head
grep -hE "RTS_NET_SMOKE RESULT" $D/host.log $D/client.log | cut -c1-200
for f in host client; do grep -h RTS_TOW_WATCH $D/$f.log | sed "s/.*RTS_TOW_WATCH //" | sort -t= -k3 -n | tail -6; done

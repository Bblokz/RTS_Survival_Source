#!/bin/bash
# net_test.sh <label> <regular|live> [null|gpu] : a host and a guest on this PC on the hills of UT_RunningGear, about three minutes.
# Compares the ground under the tracks on both with net_table.py. gpu: the guest draws, and takes pictures with -RGShots.
# Starts the games itself: run_net_smoke.ps1 joins with a fixed protocol number.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; cd $R; T=/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger
U=$T/LiveTracks/Ger_Vehicle_TigerH1_LiveTracks.Ger_Vehicle_TigerH1_LiveTracks_C
[ "$2" = regular ] && U=$T/Ger_Vehicle_TigerH1.Ger_Vehicle_TigerH1_C
RENDER="-nullrhi"; [ "$3" = gpu ] && RENDER="-RenderOffscreen -ResX=1920 -ResY=1080 -windowed -ForceRes"
D=$R/Saved/Multiplayer/rg_net_$1; mkdir -p $D; rm -f $D/host.log $D/client.log
RUN=$(python -c "import uuid; print(uuid.uuid4().hex)")
PROTOCOL=$(grep -rhoE "CurrentProtocolVersion *= *[0-9]+" Source/RTS_Survival/Game/Net/State/*.h | grep -oE "[0-9]+" | head -1)
EXE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe"
SHARED="-game -RTSMatch -M3Case=Standard -FixedSeed -unattended -nosound -nosplash -nop4 -NoTimeouts -multihome=127.0.0.1
  -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -NetSmokeSeconds=${SECONDS_RUN:-90} -NetSmokeSampleDivisor=64 -NetSmokeRunId=$RUN
  -dpcvars=t.MaxFPS=60 -RunningGearNetTest -RGUnit=$U -RGCount=6"
wait_for() { for i in $(seq $3); do grep -qE "$1" $2 2>/dev/null && return 0; kill -0 $4 2>/dev/null || return 1; sleep 1; done; return 1; }
"$EXE" $R/RTS_Survival.uproject "/Game/RTS_Survival/Maps/UnitTests/UT_RunningGear?listen?game=/Script/RTS_Survival.RTSMatchGameMode" \
  $SHARED -nullrhi -port=17917 -NetSmokeHost -NetSmokeStartTimeout=240 -abslog=$D/host.log > /dev/null 2>&1 &
HOST=$!
if ! wait_for "IpNetDriver listening on port" $D/host.log 240 $HOST; then echo "the host did not listen"; kill $HOST 2>/dev/null; exit 1; fi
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
python Source/Tools/RunningGear/net_table.py $D

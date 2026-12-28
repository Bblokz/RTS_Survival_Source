#!/bin/bash
# run_game.sh <Development|DebugGame> <null|gpu> <log name> <regular|live|both> <mode> <count> [extra switches...]
# Extra console variables go in the environment: CVARS=RTS.LiveTracks.PoseSavings=0,... run_game.sh ...
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; T=/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger
REG=$T/Ger_Vehicle_TigerH1.Ger_Vehicle_TigerH1_C; LIVE=$T/LiveTracks/Ger_Vehicle_TigerH1_LiveTracks.Ger_Vehicle_TigerH1_LiveTracks_C
CFG=$1; GFX=$2; LOG=$R/Saved/RunningGear/logs/$3.log; rm -f $LOG; UNIT=$REG; MODE=$5; COUNT=$6
[ "$4" = live ] && UNIT=$LIVE; [ "$4" = both ] && UNIT=$REG+$LIVE
shift 6
EXE=UnrealEditor.exe; [ $CFG = DebugGame ] && EXE=UnrealEditor-Win64-DebugGame.exe
RENDER="-nullrhi"; [ $GFX = gpu ] && RENDER="-RenderOffscreen -ResX=1920 -ResY=1080 -windowed -ForceRes"
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" $R/RTS_Survival.uproject \
  /Game/RTS_Survival/Maps/UnitTests/UT_RunningGear -game -unattended -nosound -nop4 -nosplash -NoLiveCoding \
  -DisablePlugins=Fab,BpGeneratorUltimate $RENDER -benchmark -fps=30 -dpcvars="t.MaxFPS=0,r.VSync=0${CVARS:+,$CVARS}" \
  -RunningGearTest -RGMode=$MODE -RGUnit=$UNIT -RGCount=$COUNT "$@" -abslog=$LOG > /dev/null 2>&1 &
GAME=$!
# The evasion scenario leaves the game open; stop this one process when its result is in the log.
while kill -0 $GAME 2>/dev/null; do
  sleep 3
  if [ $MODE = spawn ] && grep -q "RTS_VEHICLE_AVOIDANCE RESULT DONE" $LOG 2>/dev/null; then kill $GAME; break; fi
done
wait $GAME; echo "exit $? $LOG"
grep -E "RTS_RUNNING_GEAR|RTS_VEHICLE_AVOIDANCE|Fatal error|Assertion failed" $LOG | sed -E 's/^\[[^]]*\]\[ *[0-9]+\]//' | cut -c1-420

#!/bin/bash
# fleet_run.sh <null|gpu> <log name> <list file, one class path per line> <course|gallery> <count> [extra switches...]
# One test game with the vehicles of a list on UT_RunningGear. Run it through ParisMap/run_locked.py (ue or gpu).
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; LOG=$R/Saved/TrackFleet/logs/$2.log; rm -f $LOG
RENDER="-nullrhi"; [ $1 = gpu ] && RENDER="-RenderOffscreen -ResX=1600 -ResY=900 -windowed -ForceRes"
EXE=${EXE:-UnrealEditor.exe}; MAP=${MAP:-/Game/RTS_Survival/Maps/UnitTests/UT_RunningGear}
LIST=$3; MODE=$4; COUNT=$5; NAME=$2; shift 5
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" $R/RTS_Survival.uproject $MAP -game -unattended \
  -nosound -nop4 -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate $RENDER -benchmark -fps=30 \
  -dpcvars="t.MaxFPS=0,r.VSync=0${CVARS:+,$CVARS}" -RunningGearTest -RGMode=$MODE -RGUnitList=$LIST -RGCount=$COUNT \
  -RGShotName=$NAME "$@" -abslog=$LOG > /dev/null 2>&1
echo "exit $? $LOG"
grep -E "RTS_RUNNING_GEAR|Fatal error|Assertion failed" $LOG | sed -E 's/^\[[^]]*\]\[ *[0-9]+\]//' | cut -c1-420

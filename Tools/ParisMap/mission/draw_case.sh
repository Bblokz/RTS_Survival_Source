#!/bin/bash
# Plays a checked match with both windows drawn and a picture every five seconds in Saved/Paris/mission/shots.
# usage: draw_case.sh <Win|Loss|Return|Quit> [test|real]
R=D:/UE5Projects/RTS_Survival; CASE=$1; MAP=${2:-test}; LOCK="python $R/Source/Tools/ParisMap/run_locked.py"
mkdir -p $R/Saved/Paris/mission/shots; mkdir -p $R/Saved/Paris/mission/shots/old; mv $R/Saved/Paris/mission/shots/{host,guest}_*.png $R/Saved/Paris/mission/shots/old/ 2>/dev/null
for TRY in $(seq 30); do
  $LOCK gpu paris-mission --wait 60 -- $LOCK ue paris-mission --wait 4 -- \
   powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/ParisMap/mission/play_paris.ps1 -Case $CASE -Map $MAP -Draw -Extra "-RTSParisShots"
  RC=$?; [ $RC -ne 75 ] && break
done
echo "drawn case $CASE exit $RC"

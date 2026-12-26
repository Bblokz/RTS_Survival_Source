#!/bin/bash
# Plays one checked match in two windows. usage: run_case.sh <Win|Loss|Return|Quit|Long|Nest|Artery|Swallow> [map: test|real] [more game switches]
# "test" plays the copy UT_CoopParis, "real" plays Coop_Paris. Without the graphics card; logs and result in Saved/Paris/mission/play.
R=D:/UE5Projects/RTS_Survival; CASE=$1; MAP=${2:-test}; shift 2 2>/dev/null
TOOL="python $R/Source/Tools/ParisMap/run_locked.py"
LOCK="$TOOL ue paris-mission --wait"
# On the real map the first slot also holds the right to it, so nobody saves the map under a running match.
FIRST="$LOCK"; [ "$MAP" = real ] && FIRST="$TOOL map paris-mission --wait"
# Two games need two machine slots. A build that queues between them waits for the first one, so holding it while waiting
# for the second would block both for good: give up after a minute, let go and queue again.
for TRY in $(seq 30); do
  $FIRST 60 -- $LOCK 1 -- \
   powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/ParisMap/mission/play_paris.ps1 -Case $CASE -Map $MAP -Extra "$*"
  RC=$?; [ $RC -ne 75 ] && break
done
echo "case $CASE exit $RC"

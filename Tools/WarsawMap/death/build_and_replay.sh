#!/bin/bash
# Shared Development build, then one script on Ger_Warschau without pictures. An error in somebody else's file: wait five minutes, try
# again, four times at most. usage: build_and_replay.sh <script name>
D=D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death
for n in 1 2 3 4; do
  sleep 300
  python $D/../shared_build.py dev death > $D/../../../../Saved/Warsaw/death/logs/build_$n.txt 2>&1; CODE=$?
  grep -E "shared_build:|error" $D/../../../../Saved/Warsaw/death/logs/build_$n.txt | cut -c1-300
  [ $CODE = 0 ] && break
  grep -q "Environment.Warsaw.Death" $D/../../../../Saved/Warsaw/death/logs/build_$n.txt && { echo MY_ERROR; exit 1; }
done
[ $CODE = 0 ] || { echo BUILD_FAILED; exit 1; }
bash $D/play_until_done.sh $1

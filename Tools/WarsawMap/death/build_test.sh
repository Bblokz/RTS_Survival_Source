#!/bin/bash
# build_test.sh <tag> [test filter]: the shared Development build (exit 0 = this code is in the DLL), then the headless tests.
# A broken file of somebody else: waits five minutes and asks again, at most six times. An error in my own files stops it.
R=D:/UE5Projects/RTS_Survival
for TRY in 1 2 3 4 5 6; do
  OUT=$(python $R/Source/Tools/WarsawMap/shared_build.py dev death 2>&1); CODE=$?
  echo "$OUT" | tail -12 | cut -c1-260
  [ $CODE = 0 ] && exec bash /d/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death/tests.sh $1 ${2:-RTS.WarsawDeath}
  echo "$OUT" | grep -E "error" | grep -qiE "Warsaw.Death" && { echo MY_ERROR; exit 1; }
  sleep 300
done
exit 1

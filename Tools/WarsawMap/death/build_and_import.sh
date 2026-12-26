#!/bin/bash
# Shared Development build (an error in somebody else's file: wait five minutes, four tries), then import_wheat.sh. usage: build_and_import.sh <tag>
D=D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death; L=D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/logs
for n in 1 2 3 4; do
  python $D/../shared_build.py dev death > $L/build_$1_$n.txt 2>&1; CODE=$?
  grep -E "shared_build:|error" $L/build_$1_$n.txt | cut -c1-300
  [ $CODE = 0 ] && break
  grep -q "Environment.Warsaw.Death" $L/build_$1_$n.txt && { echo MY_ERROR; exit 1; }
  sleep 300
done
[ $CODE = 0 ] || { echo BUILD_FAILED; exit 1; }
bash $D/import_wheat.sh $1

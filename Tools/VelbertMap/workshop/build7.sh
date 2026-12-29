#!/bin/bash
# build7.sh   round 7 in the trial folder: covers with a crack of light, mills with the big fall (after yard_decals,yard and roof)
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/workshop; L=V:/RR_Velbert/workshop/logs
for try in 1 2 3; do
  rm -f $L/build_mills7.log
  EXE=UnrealEditor-Cmd.exe WS_NULLRHI=-nullrhi LINES_OUT=30 sh ue.sh build_mills7 workshop_build.py WS_TRIAL=1 WS_BIG=1 WS_STEPS=${STEPS:-crack,mills}
  grep -aq "RESULT" $L/build_mills7.log && break
done

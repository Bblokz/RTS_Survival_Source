#!/bin/bash
# round.sh   all assets rebuilt -> new test copy TMP_Paris_scene with the current rules -> count. Never touches Coop_Paris.
# The pictures wait in the graphics queue as their own job (both_shots.sh) and start only when logs/not_ready is gone; this script removes it at the end.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; S=$R/Source/Tools/ParisMap/living2; L=$R/Saved/Paris/living2/logs
touch $L/not_ready; rm -f $L/steps_next.txt
powershell -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tee $L/round_status.txt; grep -q "^AWAY\|^WORKING" $L/round_status.txt || { echo "STOP: the owner's status"; exit 2; }
[ "$STEPS" = none ] || { LIV2_ONLY=${STEPS:-textures,materials,meshes,sounds,fill,birds} bash $S/run_headless.sh $S/living2_build.py build | cut -c1-300; grep -q "DONE errors: 0" $L/build.log || { echo "STOP: build"; exit 3; }; }
LIV2_KEEP=1 LIV2_NAME=scene bash $S/session.sh ue 900 $S/req_survey.py $S/req_place.py $S/req_verify.py 2>&1 | cut -c1-900 | tee $L/round_place.txt
grep -q "save copy True" $L/round_place.txt && grep -q "^faults \[\] 0" $L/round_place.txt || { echo "STOP: placement"; exit 4; }
python $S/living2_count.py $R/Saved/Paris/living2/placed2.json | tee $L/round_count.txt
rm -f $L/not_ready; echo "ROUND READY $(date +%H:%M:%S)"

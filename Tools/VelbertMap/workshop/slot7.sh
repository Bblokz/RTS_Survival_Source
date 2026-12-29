#!/bin/bash
# slot7.sh   one DebugGame slot without graphics: logic test of the INSTALLED mills with the new library, then the trial effects and mills of round 7, then the logic test of the trial mills.
#   python ../run_locked.py ue vel-workshop --wait 240 --debuggame -- sh <this file>
export MSYS_NO_PATHCONV=1
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/workshop; L=V:/RR_Velbert/workshop/logs; R=D:/UE5Projects/RTS_Survival
[ -e $R/Binaries/Win64/UnrealEditor-RTS_Survival-Win64-DebugGame.dll ] || exit 76
[ -z "$SKIP_LIVE" ] && { rm -f $L/test_live7.log; LINES_OUT=60 sh ed.sh workshop_test.py test_live7 inside | grep -v "^ok" ; echo "live: $(grep -aoE 'WSP +ok|WSP ok' $L/test_live7.log | wc -l) ok, $(grep -ac 'WSP RESULT OK' $L/test_live7.log) RESULT OK"; }
rm -f $L/build_t7.log
WS_TRIAL=1 WS_BIG=1 WS_STEPS=fall,mills WS_ONLY=BP_VEL_Mill D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe $R/RTS_Survival.uproject -run=pythonscript -script="$R/Source/Tools/VelbertMap/workshop/workshop_build.py" \
  -unattended -nosplash -NoLiveCoding -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L/build_t7.log > /dev/null 2>&1
grep -aE "WSP |Error saving|LogPython: Error|Fatal|BuildFromRecipe|LogRTS.*Warning.*ecipe" $L/build_t7.log | sed 's/.*WSP //' | cut -c1-260 | tail -30
grep -aq "RESULT OK" $L/build_t7.log || { echo "trial build failed"; exit 1; }
rm -f $L/test_t7.log
[ -z "$SKIP_LIVE" ] || true
WS_TRIAL=1 LINES_OUT=60 sh ed.sh workshop_test.py test_t7 inside | grep -v "^ok"

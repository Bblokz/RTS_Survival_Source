#!/bin/sh
# sh ue.sh <script.py in this folder> <logname>   one python commandlet without graphics behind the Warsaw lock
# gated_editor.py asks for the owner status again inside the lock: the answer from before the queue can be an hour old (exit 76 = not started)
R=D:/UE5Projects/RTS_Survival; export MSYS_NO_PATHCONV=1 PYTHONDONTWRITEBYTECODE=1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tee $R/Saved/Warsaw/river/status.txt
grep -qE "HANDS_OFF|PLAYTESTING" $R/Saved/Warsaw/river/status.txt && { echo "owner status, no import"; exit 3; }
python $R/Source/Tools/WarsawMap/run_locked.py ue river --wait ${WAIT:-90} --debuggame -- python $R/Source/Tools/WarsawMap/landmarks/gated_editor.py D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe $R/RTS_Survival.uproject \
  -run=pythonscript "-script=$R/Source/Tools/WarsawMap/river/$1" -unattended -nosplash -nullrhi -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$R/Saved/Warsaw/river/$2.log > $R/Saved/Warsaw/river/$2.out 2>&1
echo exit $?; grep -E "run_locked|owner status" $R/Saved/Warsaw/river/$2.out
grep -E "RIVER|Traceback|LogPython: Error|Fatal|Assertion" $R/Saved/Warsaw/river/$2.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-330
grep -q "RIVER problems none" $R/Saved/Warsaw/river/$2.log && grep -q "RIVER done" $R/Saved/Warsaw/river/$2.log || { echo "IMPORT FAILED"; exit 1; }        # the exit code of the commandlet itself says nothing

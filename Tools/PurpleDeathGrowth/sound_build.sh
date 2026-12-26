#!/bin/sh
# Builds the editor DLL (Development) under the Paris build lock; for the sound part of the Purple Death.
LOG=D:/UE5Projects/RTS_Survival/Saved/Paris/living/pd_sound/logs/build.log
unset GIT_INDEX_FILE GIT_DIR GIT_WORK_TREE
export MSYS_NO_PATHCONV=1
python D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/run_locked.py build paris-living --wait 180 -- cmd /c "D:\\UnrealEngine\\UE5.5_ReleaseBranch\\UnrealEngine\\Engine\\Build\\BatchFiles\\Build.bat" RTS_SurvivalEditor Win64 Development "-Project=D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" -WaitMutex -NoHotReload -NoEngineChanges -Module=RTS_Survival > $LOG 2>&1
CODE=$?
grep -E "error [A-Z]*[0-9]+|: error|fatal error|LNK[0-9]+" $LOG | sort -u | cut -c1-400 | head -40
tail -3 $LOG
echo "exit $CODE"
exit $CODE

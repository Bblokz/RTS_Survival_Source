#!/bin/bash
# C++ editor build under the build lock
unset GIT_INDEX_FILE
cd /d/UE5Projects/RTS_Survival
python Source/Tools/ParisMap/run_locked.py build paris-catacombs --wait 90 -- \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Build/BatchFiles/Build.bat" RTS_SurvivalEditor Win64 Development \
  -Project="D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" -WaitMutex -NoHotReload -NoEngineChanges -Module=RTS_Survival "$@" > Saved/Paris/catacombs/build.log 2>&1
echo "exit $?"; tail -25 Saved/Paris/catacombs/build.log

#!/bin/bash
# Editor build through the lock tool. Log: Saved/Paris/streets/build.log
unset GIT_INDEX_FILE
export MSYS2_ARG_CONV_EXCL='*'
python D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/run_locked.py build paris-streets --wait 60 -- \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Build/BatchFiles/Build.bat" RTS_SurvivalEditor Win64 Development \
  -Project=D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -WaitMutex -NoHotReload -NoEngineChanges -Module=RTS_Survival \
  > D:/UE5Projects/RTS_Survival/Saved/Paris/streets/build.log 2>&1
code=$?; echo "exit $code"; tail -15 D:/UE5Projects/RTS_Survival/Saved/Paris/streets/build.log; exit $code

#!/bin/bash
# build.sh : builds the DebugGame editor module (never together with a Development build) while holding the build lock.
cd /d/UE5Projects/RTS_Survival; LOCK=Saved/AgentLocks/debuggame_build.lockdir; LOG=Saved/TowFleet/logs/build.log
until mkdir $LOCK 2>/dev/null; do sleep 15; done
echo "tow physics build $(date)" > $LOCK/owner.txt; trap 'rm -rf /d/UE5Projects/RTS_Survival/Saved/AgentLocks/debuggame_build.lockdir' EXIT
export MSYS2_ARG_CONV_EXCL='*'; unset GIT_INDEX_FILE
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Build/BatchFiles/Build.bat" RTS_SurvivalEditor Win64 DebugGame \
  -Project=D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -WaitMutex -NoHotReload -NoHotReloadFromIDE -NoEngineChanges -Module=RTS_Survival > $LOG 2>&1
echo "build exit $?"; grep -E "error C|error :|: error|LNK[12]|Total execution|Result:" $LOG | sort -u | cut -c1-300 | head -30

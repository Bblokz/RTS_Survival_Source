#!/bin/bash
# Builds the Development editor module under the shared build lock; proves the DLL changed. Log: Saved/Nebelwerfer/logs/build.log
cd /d/UE5Projects/RTS_Survival || exit 1
LOCK=Saved/AgentLocks/debuggame_build.lockdir
mkdir "$LOCK" 2>/dev/null || { echo "LOCK HELD: $(cat $LOCK/owner.txt)"; exit 2; }
echo "nebelwerfer session, Development editor build $(date)" > $LOCK/owner.txt
trap 'rm -f $LOCK/owner.txt; rmdir $LOCK' EXIT
DLL=Binaries/Win64/UnrealEditor-RTS_Survival.dll
BEFORE=$(stat -c %Y $DLL)
powershell -NoProfile -Command "& 'D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Build/BatchFiles/Build.bat' RTS_SurvivalEditor Win64 Development '-Project=D:/UE5Projects/RTS_Survival/RTS_Survival.uproject' -WaitMutex -MaxParallelActions=8; exit \$LASTEXITCODE" > Saved/Nebelwerfer/logs/build.log 2>&1
CODE=$?
echo "build exit $CODE"
grep -E "error|Result:|Total execution" Saved/Nebelwerfer/logs/build.log | tail -12
[ $CODE -eq 0 ] && [ "$(stat -c %Y $DLL)" -gt "$BEFORE" ] && echo "DLL UPDATED" || echo "DLL NOT UPDATED BY THIS BUILD"
exit $CODE

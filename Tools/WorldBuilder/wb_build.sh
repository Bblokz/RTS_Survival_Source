#!/bin/sh
# Builds the world builder worktree. Usage: wb_build.sh [target] [configuration]; prints errors and the result.
# Eight actions at most, so that a game of another session can run beside a build. Waits for other UnrealBuildTool runs (-WaitMutex). Never pass -ForceHotReload (it can wipe the engine manifests).
TARGET=${1:-RTS_SurvivalEditor}; CONFIG=${2:-Development}
ROOT=D:/UE5Projects/RTS_WorldBuilder
LOG=$ROOT/Saved/WorldBuilder/logs/build_$TARGET.log
export MSYS_NO_PATHCONV=1
"/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Build/BatchFiles/Build.bat" $TARGET Win64 $CONFIG "-Project=$ROOT/RTS_SurvivalWorldBuilder.uproject" -WaitMutex -NoHotReload -MaxParallelActions=${WB_PARALLEL:-8} > $LOG 2>&1
CODE=$?
grep -E "error [A-Z]*[0-9]+|: error|fatal error|LNK[0-9]+" $LOG | sort -u | cut -c1-400 | head -40
tail -2 $LOG
echo "exit $CODE"
exit $CODE

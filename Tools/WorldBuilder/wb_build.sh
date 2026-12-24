#!/bin/sh
# Builds the world builder worktree. Usage: wb_build.sh [target] [configuration]; prints errors and the result.
# Eight actions at most, so that a game of another session can run beside a build. Waits for other UnrealBuildTool runs (-WaitMutex). Never pass -ForceHotReload (it can wipe the engine manifests).
TARGET=${1:-RTS_SurvivalEditor}; CONFIG=${2:-DebugGame}
ROOT=D:/UE5Projects/RTS_WorldBuilder
LOG=$ROOT/Saved/WorldBuilder/logs/build_$TARGET.log
# A build that has the lock but no memory blocks the builds of every other session, so wait for memory first.
# Stopping this script does not stop UnrealBuildTool: end its dotnet.exe with this project on the command line as well.
free_gb() { powershell -NoProfile -Command "[int]((Get-CimInstance Win32_OperatingSystem).FreeVirtualMemory/1MB)" | tr -d '\r'; }
until [ "$(free_gb)" -ge "${WB_MIN_FREE_GB:-24}" ]; do sleep 30; done
# UnrealBuildTool asks git which files are new and compiles those one by one. With an index file of a snapshot in the
# environment git calls the whole engine new: 28,000 compiles into the engine folder that all projects share (2026-12-23).
unset GIT_INDEX_FILE GIT_DIR GIT_WORK_TREE
# -NoEngineChanges: stop instead of building anything in the engine folder.
# The editor target builds only our module. A whole target also writes the 236 version files of the engine again whenever
# another project made a new build plan, which -NoEngineChanges refuses. WB_WHOLE=1 builds the whole target: needed once
# after the engine got a new build id (then ask the owner), or when another module of the game changed.
MODULE=; [ "$TARGET" = RTS_SurvivalEditor ] && [ -z "$WB_WHOLE" ] && MODULE=-Module=RTS_Survival
# Other modules of the project to build along, such as a plugin that a merge changed: WB_MODULES="ShaderCompilationScreen".
[ -n "$MODULE" ] && for EACH in $WB_MODULES; do MODULE="$MODULE -Module=$EACH"; done
export MSYS_NO_PATHCONV=1
"/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Build/BatchFiles/Build.bat" $TARGET Win64 $CONFIG "-Project=$ROOT/RTS_SurvivalWorldBuilder.uproject" -WaitMutex -NoHotReload -NoEngineChanges $MODULE -MaxParallelActions=${WB_PARALLEL:-8} > $LOG 2>&1
CODE=$?
grep -E "error [A-Z]*[0-9]+|: error|fatal error|LNK[0-9]+" $LOG | sort -u | cut -c1-400 | head -40
tail -2 $LOG
echo "exit $CODE"
exit $CODE

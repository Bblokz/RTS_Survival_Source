#!/usr/bin/env bash
# Builds RTS_SurvivalEditor Win64 DebugGame (never Development) holding the DebugGame lock.
source "$(dirname "$0")/roof_grenade_locks.sh"
LOG=/d/UE5Projects/RTS_Survival/Saved/FieldKits/RoofGrenade/build.log
take_lock debuggame_build.lockdir
"/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Build/BatchFiles/Build.bat" RTS_SurvivalEditor Win64 DebugGame \
  "-Project=D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" -WaitMutex -NoHotReloadFromIDE > "$LOG" 2>&1
RC=$?
release_lock debuggame_build.lockdir
echo "BUILD RC=$RC $(date)"
grep -E "error|Error C|warning C4|Result:" "$LOG" | head -40
tail -3 "$LOG"

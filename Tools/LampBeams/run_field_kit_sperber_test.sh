#!/usr/bin/env bash
# Runs UFieldKitSperberTestSubsystem (-FieldKitSperberValidate) on RTS_ToCopySmall: the searchlight truck's beam, then
# the Sperber Night Sight kit on player Panther D / G / II (and one trained after the research), none on an enemy
# Panther, and the lamp gone with a killed Panther. Holds Saved/AgentLocks/debuggame_build.lockdir for the run.
set -u
MAP="${MAP:-/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall}"
ENGINE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
LOG="D:/UE5Projects/RTS_Survival/Saved/FieldKits/Sperber/SperberTest.log"
LOCKS="/d/UE5Projects/RTS_Survival/Saved/AgentLocks"
mkdir -p "$(dirname "$LOG")"
until mkdir "$LOCKS/debuggame_build.lockdir" 2>/dev/null; do sleep 15; done
echo "sperber-night-sight test $(date)" > "$LOCKS/debuggame_build.lockdir/owner.txt"
MSYS_NO_PATHCONV=1 "$ENGINE" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" "$MAP" \
  -game -unattended -nosound -DisablePlugins=Fab -benchmark -fps=30 -nullrhi \
  -FieldKitSperberValidate -abslog="$LOG" > /dev/null 2>&1
echo "exit=$? log=$LOG"
rm -rf "${LOCKS:?}/debuggame_build.lockdir"
grep -E "RTS_FIELDKIT_SPERBER (CHECK FAIL|RESULT)|Sperber Night Sight" "$LOG"

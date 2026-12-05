#!/usr/bin/env bash
# Runs UFieldKitRecoveryCrewTestSubsystem on RTS_ToCopySmall (Docs/Units/FieldKit_RecoveryCrews.md):
# research the kit, check the crews of a standing Light Steel Forge and a Medium Tank Factory that deploys later,
# the repair inside the range only, the range disc on selection, and crew removal on pack-up and factory death.
# Holds Saved/AgentLocks/debuggame_build.lockdir and waits until no other DebugGame editor runs.
set -u
MAP="${MAP:-/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall}"
ENGINE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
OUT="D:/UE5Projects/RTS_Survival/Saved/FieldKits/RecoveryCrews"
LOCKS="/d/UE5Projects/RTS_Survival/Saved/AgentLocks"
LOG="$OUT/RecoveryCrewTest.log"
mkdir -p "$OUT"
until mkdir "$LOCKS/debuggame_build.lockdir" 2>/dev/null; do sleep 15; done
echo "recovery-crews test $(date)" > "$LOCKS/debuggame_build.lockdir/owner.txt"
while tasklist 2>/dev/null | grep -qi "UnrealEditor-Win64-DebugGame"; do sleep 15; done
MSYS_NO_PATHCONV=1 "$ENGINE" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" "$MAP" \
  -game -unattended -nosound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -benchmark -fps=30 -nullrhi \
  -FieldKitRecoveryCrewValidate -abslog="$LOG"
echo "exit=$? log=$LOG"
rm -f "$LOCKS/debuggame_build.lockdir/owner.txt"; rmdir "$LOCKS/debuggame_build.lockdir"
grep -E "RTS_RECOVERYCREW_TEST (CHECK FAIL|RESULT|research|START|phase)" "$LOG"

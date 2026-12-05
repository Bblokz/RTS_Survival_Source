#!/usr/bin/env bash
# Runs UFieldKitTraverseTestSubsystem (-FieldKitTraverseValidate) on RTS_ToCopySmall: spawns every Electric Turret
# Drive vehicle and variant plus controls, researches the kit and checks the turret speeds (+33 %), a vehicle built
# afterwards, and that a stun or veterancy level-up around the research does not wipe the boost.
# Hold Saved/AgentLocks/debuggame_build.lockdir while this runs (it locks the DebugGame DLL).
set -u
MAP="${MAP:-/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall}"
ENGINE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
LOG="D:/UE5Projects/RTS_Survival/Saved/FieldKits/FieldKitTraverseTest.log"
mkdir -p "$(dirname "$LOG")"
MSYS_NO_PATHCONV=1 "$ENGINE" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" "$MAP" \
  -game -unattended -nosound -DisablePlugins=Fab -benchmark -fps=30 -nullrhi \
  -FieldKitTraverseValidate -abslog="$LOG"
echo "exit=$? log=$LOG"
grep -E "RTS_FIELDKIT_TRAVERSE|RTS_TECH_SETUP" "$LOG"

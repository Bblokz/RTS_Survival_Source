#!/usr/bin/env bash
# Runs UFieldKitBurrowerTestSubsystem (-FieldKitBurrowerValidate) on RTS_ToCopySmall: two Scavenger squads and an Elite
# Scavenger control, research of Tech_FieldKit_BurrowerStG44 through the controller tech map, then one StG 44 Burrower
# per Scavenger squad, a squad trained afterwards, a second apply, and a killed kit soldier counted as missing.
# Hold Saved/AgentLocks/debuggame_build.lockdir while this runs (it loads the DebugGame DLL).
set -u
MAP="${MAP:-/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall}"
ENGINE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
LOG="D:/UE5Projects/RTS_Survival/Saved/FieldKits/FieldKitBurrowerTest.log"
mkdir -p "$(dirname "$LOG")"
MSYS_NO_PATHCONV=1 "$ENGINE" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" "$MAP" \
  -game -unattended -nosound -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding \
  -FieldKitBurrowerValidate -abslog="$LOG"
echo "exit=$? log=$LOG"
grep -E "RTS_FIELDKIT_BURROWER" "$LOG"

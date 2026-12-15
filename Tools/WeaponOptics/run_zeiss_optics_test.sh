#!/usr/bin/env bash
# Runs UFieldKitZeissTestSubsystem (-FieldKitZeissValidate) on RTS_ToCopySmall: the Sniper Loft research is refused
# without a Communication Center and allowed with one; after Tech_FieldKit_ZeissOptics the player's StG 44s (and an
# FG 42 handed to a player soldier) show the _Zeiss mesh, a squad trained later too; the enemy's and other guns don't.
# Hold Saved/AgentLocks/debuggame_build.lockdir while this runs (it loads the DebugGame DLL).
set -u
MAP="${MAP:-/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall}"
ENGINE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
LOG="D:/UE5Projects/RTS_Survival/Saved/FieldKits/FieldKitZeissTest.log"
mkdir -p "$(dirname "$LOG")"
MSYS_NO_PATHCONV=1 "$ENGINE" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" "$MAP" \
  -game -unattended -nosound -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding \
  -FieldKitZeissValidate -abslog="$LOG"
echo "exit=$? log=$LOG"
grep -E "RTS_FIELDKIT_ZEISS" "$LOG"

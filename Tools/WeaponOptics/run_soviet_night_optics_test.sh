#!/usr/bin/env bash
# Runs -SovietNightOpticsValidate on RTS_ToCopySmall for the Research Center and mission squad unlocks.
# Hold Saved/AgentLocks/debuggame_build.lockdir while this runs (it loads the DebugGame DLL).
set -u
MAP="${MAP:-/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall}"
ENGINE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
LOG="D:/UE5Projects/RTS_Survival/Saved/FieldKits/SovietNightOpticsTest.log"
mkdir -p "$(dirname "$LOG")"
MSYS_NO_PATHCONV=1 "$ENGINE" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" "$MAP" \
  -game -unattended -nosound -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding \
  -SovietNightOpticsValidate -abslog="$LOG"
status=$?
echo "exit=$status log=$LOG"
grep -E "RTS_SOVIET_NIGHT_OPTICS" "$LOG"
[[ $status -eq 0 ]] && grep -q "RTS_SOVIET_NIGHT_OPTICS RESULT PASS" "$LOG"

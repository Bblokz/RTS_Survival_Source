#!/usr/bin/env bash
# Runs setup_field_kit_recovery_crews.py in a throwaway headless DebugGame editor (Docs/Units/FieldKit_RecoveryCrews.md).
# Usage: run_setup_field_kit_recovery_crews.sh [own|shared|<steps...>]
#   own     crew effect material       (only this kit's own assets)
#   shared  buttons research techmap   (Buttons_DataTableb, Schuerzen Rack, player controller: holds
#           Saved/AgentLocks/fieldkit_shared_assets.lockdir for the whole editor run)
#   none    every step in one editor run, holding both locks
# Every run holds Saved/AgentLocks/debuggame_build.lockdir and waits until no other DebugGame editor runs.
# Log: Saved/FieldKits/RecoveryCrews/setup_<label>.log; the techmap step lists every GetPlayerTechs entry
# (RTS_TECH_SETUP existing ...).
set -u
PROJECT="D:/UE5Projects/RTS_Survival"
ENGINE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
SCRIPT="$PROJECT/Source/Tools/FieldKits/setup_field_kit_recovery_crews.py"
LOCKS="/d/UE5Projects/RTS_Survival/Saved/AgentLocks"

take_lock() {
  until mkdir "$LOCKS/$1" 2>/dev/null; do sleep 15; done
  echo "recovery-crews setup $(date)" > "$LOCKS/$1/owner.txt"
  if [ "$1" = debuggame_build.lockdir ]; then
    while tasklist 2>/dev/null | grep -qi "UnrealEditor-Win64-DebugGame"; do sleep 15; done
  fi
  echo "LOCK $1 taken $(date)"
}

release_lock() {
  rm -f "$LOCKS/$1/owner.txt"
  rmdir "$LOCKS/$1"
  echo "LOCK $1 released $(date)"
}

# Lock order: DebugGame first, then the shared assets (same order as the other kit runners).
run_steps() {
  local label="$1" shared="$2" steps="$3" log="$PROJECT/Saved/FieldKits/RecoveryCrews/setup_$1.log"
  mkdir -p "$PROJECT/Saved/FieldKits/RecoveryCrews"
  take_lock debuggame_build.lockdir
  [ "$shared" = yes ] && take_lock fieldkit_shared_assets.lockdir
  MSYS_NO_PATHCONV=1 "$ENGINE" "$PROJECT/RTS_Survival.uproject" -nullrhi \
    "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" \
    "-ExecutePythonScript=$SCRIPT $steps" -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding \
    -abslog="$log" > /dev/null 2>&1
  echo "$label exit=$?"
  [ "$shared" = yes ] && release_lock fieldkit_shared_assets.lockdir
  release_lock debuggame_build.lockdir
  grep -E "FIELDKIT_SETUP|RTS_TECH_SETUP" "$log"
}

case "${1:-}" in
  own) run_steps own no "crew effect material" ;;
  shared) run_steps shared yes "buttons research techmap" ;;
  "") run_steps all yes "crew effect material buttons research techmap" ;;
  *) run_steps custom yes "$*" ;;
esac

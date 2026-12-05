#!/usr/bin/env bash
# Runs setup_field_kit_roof_grenade.py in throwaway headless DebugGame editors (Docs/Units/FieldKit_RoofGrenadeLauncher.md).
# Usage: run_setup_field_kit_roof_grenade.sh [own|shared|<steps...>]
#   own     gunner sockets effect          (only this kit's own assets)
#   shared  mounts buttons research techmap (vehicle Blueprints, Buttons_DataTableb, Fuel Expansion, player
#           controller: holds Saved/AgentLocks/fieldkit_shared_assets.lockdir for the whole editor run)
#   none    own, then shared
# Every run holds Saved/AgentLocks/debuggame_build.lockdir (one DebugGame build or headless run at a time).
set -u
PROJECT="D:/UE5Projects/RTS_Survival"
ENGINE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
SCRIPT="$PROJECT/Source/Tools/FieldKits/setup_field_kit_roof_grenade.py"
OWN_STEPS="gunner sockets effect"
SHARED_STEPS="mounts buttons research techmap"

source "$(dirname "$0")/roof_grenade_locks.sh"

# Lock order: DebugGame first, then the shared assets, so two sessions never wait on each other's second lock.
run_steps() {
  local label="$1" shared="$2" steps="$3" log="$PROJECT/Saved/FieldKits/RoofGrenade/setup_$1.log"
  take_lock debuggame_build.lockdir
  [ "$shared" = yes ] && take_lock fieldkit_shared_assets.lockdir
  MSYS_NO_PATHCONV=1 "$ENGINE" "$PROJECT/RTS_Survival.uproject" -nullrhi     "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall"     "-ExecCmds=py $SCRIPT $steps" -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding     -abslog="$log" > /dev/null 2>&1
  echo "$label exit=$?"
  [ "$shared" = yes ] && release_lock fieldkit_shared_assets.lockdir
  release_lock debuggame_build.lockdir
  grep -E "FIELDKIT_SETUP|RTS_TECH_SETUP RESULT" "$log"
}

case "${1:-}" in
  own) run_steps own no "$OWN_STEPS" ;;
  shared) run_steps shared yes "$SHARED_STEPS" ;;
  "") run_steps own no "$OWN_STEPS" && run_steps shared yes "$SHARED_STEPS" ;;
  *) run_steps custom yes "$*" ;;
esac

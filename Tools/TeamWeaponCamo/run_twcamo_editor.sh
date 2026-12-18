#!/usr/bin/env bash
# Runs one team weapon camo python script (Source/Tools/TeamWeaponCamo/<script>.py) in a throwaway headless DebugGame
# editor. Takes Saved/AgentLocks/debuggame_build.lockdir (and fieldkit_shared_assets.lockdir with "shared"; "shared" is for saves to shared assets).
# Usage: run_twcamo_editor.sh <script.py> [shared] [script args...]
# TWCAMO_RHI=-RenderOffscreen gives the editor a renderer (skeletal mesh FBX export asserts under -nullrhi).
set -u
SCRIPT="$1"; shift
LOCKS="/d/UE5Projects/RTS_Survival/Saved/AgentLocks"
ENGINE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
OUT="D:/UE5Projects/RTS_Survival/Saved/TeamWeaponCamo"
LOG="$OUT/$(basename "$SCRIPT" .py).log"
# A script run from its Source/Tools path does not execute: run a copy.
COPY="$OUT/run_$(basename "$SCRIPT")"
SHARED=0
if [ "${1:-}" = "shared" ]; then SHARED=1; shift; fi
take() {
  until mkdir "$LOCKS/$1" 2>/dev/null; do sleep 15; done
  echo "team-weapon-camo session $(date)" > "$LOCKS/$1/owner"
}
mkdir -p "$OUT"
cp "D:/UE5Projects/RTS_Survival/Source/Tools/TeamWeaponCamo/$SCRIPT" "$COPY"
take debuggame_build.lockdir
[ $SHARED = 1 ] && take fieldkit_shared_assets.lockdir
[ -n "${TWCAMO_NOWAIT:-}" ] || while tasklist 2>/dev/null | grep -qi "UnrealEditor-Win64-DebugG"; do sleep 15; done
MSYS_NO_PATHCONV=1 "$ENGINE" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" ${TWCAMO_RHI:--nullrhi} \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" \
  "-ExecCmds=py $COPY $*" -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding \
  -abslog="$LOG" > /dev/null 2>&1
echo "exit=$? log=$LOG"
[ $SHARED = 1 ] && rm -rf "$LOCKS/fieldkit_shared_assets.lockdir"
rm -rf "$LOCKS/debuggame_build.lockdir"
grep -E "TWCAMO|Error: Traceback|Error:   File|Error: [A-Za-z]*Error" "$LOG" | head -40

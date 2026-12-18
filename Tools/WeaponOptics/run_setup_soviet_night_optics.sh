#!/usr/bin/env bash
# Runs setup_soviet_night_optics.py in a throwaway headless DebugGame editor. Pass step names to run only those.
# Hold Saved/AgentLocks/debuggame_build.lockdir and fieldkit_shared_assets.lockdir while it runs.
set -u
ENGINE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
LOG="D:/UE5Projects/RTS_Survival/Saved/FieldKits/SovietNightOpticsSetup.log"
# A script run from its Source/Tools path does not execute: run a copy.
COPY="D:/UE5Projects/RTS_Survival/Saved/FieldKits/setup_soviet_night_optics_run.py"
mkdir -p "$(dirname "$LOG")"
cp "D:/UE5Projects/RTS_Survival/Source/Tools/WeaponOptics/setup_soviet_night_optics.py" "$COPY" || exit 1
MSYS_NO_PATHCONV=1 "$ENGINE" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" -nullrhi \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" \
  "-ExecCmds=py $COPY $*" -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog="$LOG"
status=$?
echo "exit=$status log=$LOG"
grep -E "SOVIET_NIGHT_SETUP" "$LOG"
[[ $status -eq 0 ]] && grep -q "SOVIET_NIGHT_SETUP RESULT PASS" "$LOG"

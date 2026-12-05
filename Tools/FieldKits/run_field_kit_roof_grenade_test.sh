#!/usr/bin/env bash
# Runs UFieldKitRoofGrenadeTestSubsystem (-FieldKitRoofGrenadeValidate) on RTS_ToCopySmall: spawns every Puma and
# Sd.Kfz. 234/3 variant plus an Sd.Kfz. 231 control, researches the Roof Grenade Launcher kit and checks each gunner,
# then that he ignores an enemy vehicle at 8 m and infantry at 15 m and fires at (and burns) infantry at 8 m.
# Usage: run_field_kit_roof_grenade_test.sh [capture]   capture = render offscreen and save pictures per vehicle to
#        Saved/FieldKits/RoofGrenade/Capture (check nvidia-smi first: a render run needs ~2 GB of GPU memory).
# Holds Saved/AgentLocks/debuggame_build.lockdir for the run.
set -u
MAP="${MAP:-/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall}"
ENGINE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
LOG="D:/UE5Projects/RTS_Survival/Saved/FieldKits/RoofGrenade/RoofGrenadeTest.log"
source "$(dirname "$0")/roof_grenade_locks.sh"
if [ "${1:-}" = "capture" ]; then
  RENDER=(-RenderOffscreen -windowed -ResX=1280 -ResY=720 "-ExecCmds=r.TextureStreaming 0"
          -FKCapture=D:/UE5Projects/RTS_Survival/Saved/FieldKits/RoofGrenade/Capture)
else
  RENDER=(-nullrhi)
fi
take_lock debuggame_build.lockdir
MSYS_NO_PATHCONV=1 "$ENGINE" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" "$MAP" \
  -game -unattended -nosound -DisablePlugins=Fab -benchmark -fps=30 "${RENDER[@]}" \
  -FieldKitRoofGrenadeValidate -abslog="$LOG" > /dev/null 2>&1
echo "exit=$? log=$LOG"
release_lock debuggame_build.lockdir
grep -E "RTS_ROOFGRENADE_TEST (CHECK FAIL|RESULT|START|WEAPON|HOST)|Field kit" "$LOG"

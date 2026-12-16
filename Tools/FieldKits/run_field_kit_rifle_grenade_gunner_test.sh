#!/usr/bin/env bash
# Runs UFieldKitRoofGrenadeTestSubsystem with -FieldKitRifleGrenadeGunnerValidate on RTS_ToCopySmall: spawns every StuG III,
# Marder, Panzerjager I and Wespe variant plus a Pz IV F1 control, researches the Rifle-Grenade Gunner kit and checks each
# gunner, then that he ignores an enemy vehicle at 8 m and infantry at 26 m and fires at infantry 8 m away lined up behind a 9 m wall at 4 m
# (his lob must be raised over it; no ground fire).
# Usage: run_field_kit_rifle_grenade_gunner_test.sh [capture]   capture = render offscreen and save pictures per vehicle to
#        Saved/FieldKits/RifleGrenadeGunner/Capture (check nvidia-smi first: a render run needs ~2 GB of GPU memory).
# Holds Saved/AgentLocks/debuggame_build.lockdir for the run.
set -u
MAP="${MAP:-/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall}"
ENGINE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
LOG="D:/UE5Projects/RTS_Survival/Saved/FieldKits/RifleGrenadeGunner/RifleGrenadeGunnerTest.log"
source "$(dirname "$0")/roof_grenade_locks.sh"
if [ "${1:-}" = "capture" ]; then
  RENDER=(-RenderOffscreen -windowed -ResX=1280 -ResY=720 "-ExecCmds=r.TextureStreaming 0"
          -FKCapture=D:/UE5Projects/RTS_Survival/Saved/FieldKits/RifleGrenadeGunner/Capture)
else
  RENDER=(-nullrhi)
fi
take_lock debuggame_build.lockdir
MSYS_NO_PATHCONV=1 "$ENGINE" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" "$MAP" \
  -game -unattended -nosound -DisablePlugins=Fab -benchmark -fps=30 "${RENDER[@]}" \
  -FieldKitRifleGrenadeGunnerValidate -abslog="$LOG" > /dev/null 2>&1
echo "exit=$? log=$LOG"
release_lock debuggame_build.lockdir
grep -E "RTS_ROOFGRENADE_TEST (CHECK FAIL|RESULT|START|WEAPON|HOST)|Field kit" "$LOG"

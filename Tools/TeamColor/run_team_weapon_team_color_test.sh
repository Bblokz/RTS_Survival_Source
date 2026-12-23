#!/bin/bash
# Runs the team weapon team colour delivery test (-TeamWeaponTeamColorTest, UTeamWeaponTeamColorTestSubsystem) offscreen.
# Spawns German Pak 40 and Flak 88 squads for the player with Red picked, checks custom primitive data 4-7 on the gun
# meshes, then hands the guns to player 2 (must clear) and back (must return). Also checks the Pak 38 expansion and a
# Soviet Yak-3 spawned for the player (coloured) and for player 2 (not coloured), and a Soviet wall the same way plus
# an owner change (clears) and back (returns), and infantry squads and gun crews (body only, no equipment).
# Usage: run_team_weapon_team_color_test.sh [map] [X,Y]   (TWTC_RHI=-nullrhi: without the graphics card)
MAP=${1:-/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall}
AT=${2:-16796,-15808}
EDITOR=${RTS_EDITOR:-/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe}
LOG=D:/UE5Projects/RTS_Survival/Saved/Logs/TeamWeaponTeamColor.log
MSYS_NO_PATHCONV=1 timeout 900 "$EDITOR" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" "$MAP" -game -unattended -nop4 \
  -nosound ${TWTC_RHI:--RenderOffscreen} -windowed -ResX=1280 -ResY=720 -DisablePlugins=Fab -benchmark -fps=30 \
  -TeamWeaponTeamColorTest "-TWTCAt=$AT" "-abslog=$LOG" > /dev/null 2>&1
echo "exit $?"
grep "RTS_TWTC" "$LOG" | sed 's/^.*LogRTSTeamWeaponTeamColor: Display: //'

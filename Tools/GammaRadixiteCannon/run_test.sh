#!/bin/sh
# Headless -GammaCannonValidate (Weapons/WeaponData/Tests/GammaCannonTestSubsystem) on the DebugGame build.
# usage: run_test.sh [extra args]; log in Saved/GammaCannon/test_<time>.log
LOG="D:/UE5Projects/RTS_Survival/Saved/GammaCannon/test_$(date +%H%M%S).log"
export MSYS_NO_PATHCONV=1
. "$(dirname "$0")/own_settings.sh"
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -game \
  -unattended -nosound -nullrhi -DisablePlugins=Fab -NoLiveCoding \
  -GammaCannonValidate -GammaCannonAnchorX=-2642 -GammaCannonAnchorY=-4082 "$@" -GameUserSettingsINI="$OWN_SETTINGS" -abslog=$LOG > /dev/null 2>&1
echo "LOG $LOG"
grep -E "RTS_GAMMA_CANNON_TEST" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//'

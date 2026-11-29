#!/bin/sh
# Headless -PantherturmValidate (Buildings/BuildingExpansion/Tests/PantherturmTestSubsystem) on the DebugGame build.
# usage: run_schuerzen_test.sh [extra args, e.g. -nullrhi]; log in Saved/Pantherturm/test_<time>.log
LOG="D:/UE5Projects/RTS_Survival/Saved/Pantherturm/test_$(date +%H%M%S).log"
export MSYS_NO_PATHCONV=1
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -game \
  -unattended -nosound -windowed -ResX=1280 -ResY=720 -DisablePlugins=Fab -NoLiveCoding \
  -PantherturmValidate -PantherturmAnchorX=-2642 -PantherturmAnchorY=-4082 "$@" \
  -LogCmds="LogWallHoleDamage Verbose, LogBxpVatLoop Log" -abslog=$LOG > /dev/null 2>&1
echo "LOG $LOG"
grep -E "RTS_PANTHERTURM_TEST|RTS_BXP_VATLOOP" "$LOG"

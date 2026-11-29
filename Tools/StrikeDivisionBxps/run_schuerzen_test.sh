#!/bin/sh
# Headless -SchuerzenRackValidate (Buildings/BuildingExpansion/Tests/SchuerzenRackTestSubsystem) on the DebugGame build.
# usage: run_schuerzen_test.sh [extra args, e.g. -nullrhi]; log in Saved/SchuerzenRack/test_<time>.log
LOG="D:/UE5Projects/RTS_Survival/Saved/SchuerzenRack/test_$(date +%H%M%S).log"
export MSYS_NO_PATHCONV=1
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -game \
  -unattended -nosound -windowed -ResX=1280 -ResY=720 -DisablePlugins=Fab -NoLiveCoding \
  -SchuerzenRackValidate -SchuerzenAnchorX=-2642 -SchuerzenAnchorY=-4082 "$@" \
  -LogCmds="LogWallHoleDamage Verbose, LogSchuerzenRackBonus Log, LogBxpVatLoop Log" -abslog=$LOG > /dev/null 2>&1
echo "LOG $LOG"
grep -E "RTS_SCHUERZEN_TEST|RTS_SCHUERZEN_BONUS|RTS_BXP_VATLOOP" "$LOG"

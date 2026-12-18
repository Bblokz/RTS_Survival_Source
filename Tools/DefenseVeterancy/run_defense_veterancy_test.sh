#!/bin/bash
# Headless pit and bunker veterancy check (-DefenseVeterancyTest, UDefenseVeterancyTestSubsystem): spawns weapon pits of
# both factions, feeds each kills until it is promoted, raises it to level three and checks the "Steady crew" bonuses
# and the veterancy camo slots. Prints the RTS_DVT lines; the last one is "RTS_DVT RESULT PASS|FAIL ...".
# Usage: run_defense_veterancy_test.sh [ClassPath;ClassPath...] [map] [X,Y]
BXPS=$1
MAP=${2:-/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall}
AT=${3:-16796,-15808}
EDITOR=${RTS_EDITOR:-/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe}
LOG=D:/UE5Projects/RTS_Survival/Saved/Logs/DefenseVeterancyTest.log
ARGS=(-DefenseVeterancyTest "-DVTAt=$AT")
if [ -n "$BXPS" ]; then
  ARGS+=("-DVTBxps=$BXPS")
fi
MSYS_NO_PATHCONV=1 timeout 1200 "$EDITOR" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" "$MAP" -game -unattended -nop4 \
  -nosound -RenderOffscreen -windowed -ResX=1280 -ResY=720 -DisablePlugins=Fab -benchmark -fps=30 \
  "${ARGS[@]}" "-abslog=$LOG" > /dev/null 2>&1
echo "exit $?"
grep "RTS_DVT" "$LOG" | sed 's/^.*LogRTSDefenseVeterancyTest: Display: //'

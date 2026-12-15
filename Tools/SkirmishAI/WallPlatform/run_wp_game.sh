#!/bin/sh
# Throwaway rendered editor for wp_headless_test.py (never the shared editor).
# usage: run_wp_game.sh [env assignments...]   pictures + result.json in Saved/SkirmishAI/WallPlatform/test/
export MSYS_NO_PATHCONV=1
for kv in "$@"; do export "$kv"; done
export WP_WALL_BP="${WP_WALL_BP:-/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/Rus_Building_Wall_Soviet.Rus_Building_Wall_Soviet_C}"
rm -rf D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/WallPlatform/test
LOG=D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/WallPlatform/logs/headless_test.log
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject \
  -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall \
  "-ExecCmds=py D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishAI/WallPlatform/wp_headless_test.py" \
  -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep "WPTEST" $LOG | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-400

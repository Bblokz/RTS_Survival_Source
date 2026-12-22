#!/bin/sh
# Makes the palette pictures as PNG files in Saved/WorldBuilder/icons; wb_import_icons.py turns them into textures.
# Usage: wb_icons.sh objects | wb_icons.sh units | wb_icons.sh landscape <Theme>
# "units" needs the list that wb_catalog_build.write_unit_models() makes in the throwaway editor.
export MSYS_NO_PATHCONV=1
WHAT=${1:?objects, units or landscape}; THEME=${2:-Desert}
ROOT=D:/UE5Projects/RTS_WorldBuilder
LOG=$ROOT/Saved/WorldBuilder/logs/icons_${WHAT}_$THEME.log
EXTRA=; if [ "$WHAT" = objects ]; then EXTRA=-RTSWorldBuilderPictureObjects; fi
if [ "$WHAT" = units ]; then EXTRA=-RTSWorldBuilderPictureModels=$ROOT/Saved/WorldBuilder/unit_models.txt; fi
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $ROOT/RTS_SurvivalWorldBuilder.uproject \
  "/Game/RTS_Survival/WorldBuilder/Maps/WB_Template_$THEME?game=/Script/RTS_Survival.WorldBuilderGameMode?bare" -game \
  -RTSWorldBuilderPictures=$ROOT/Saved/WorldBuilder/icons $EXTRA -unattended -nosplash -nosound -RenderOffscreen -windowed \
  -ResX=640 -ResY=360 -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep -oE "RTS_WORLDBUILDER_PICTURES.*" "$LOG"
grep -E "Fatal error|Assertion failed|Ensure condition|Error: " "$LOG" | cut -c1-260 | sort | uniq -c | sort -rn | head -40

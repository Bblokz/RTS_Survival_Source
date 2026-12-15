#!/bin/bash
# Spawns every vehicle class in a list in game (-VeterancyCamoInventory, UVeterancyCamoInventorySubsystem) and writes
# what each mesh slot wears at runtime: vehicle, actor, component, mesh, slot, material.
# Usage: run_veterancy_camo_inventory.sh <class list> <out tsv> [map] [X,Y]
LIST=$1
OUT=$2
MAP=${3:-/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall}
AT=${4:-16796,-15808}
EDITOR=${RTS_EDITOR:-/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe}
LOG=D:/UE5Projects/RTS_Survival/Saved/Logs/VeterancyCamoInventory.log
MSYS_NO_PATHCONV=1 timeout 1800 "$EDITOR" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" "$MAP" -game -unattended -nop4 \
  -nosound -RenderOffscreen -windowed -ResX=1280 -ResY=720 -DisablePlugins=Fab -benchmark -fps=30 \
  -VeterancyCamoInventory "-VCIList=$LIST" "-VCIOut=$OUT" "-VCIAt=$AT" "-abslog=$LOG" > /dev/null 2>&1
echo "exit $?"
grep "RTS_VCI" "$LOG" | sed 's/^.*LogRTSVeterancyCamoInventory: Display: //'

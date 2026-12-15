#!/bin/bash
# Headless veterancy camo check (-VeterancyCamoTest, UVeterancyCamoTestSubsystem): spawns German vehicles, checks they
# keep their camo below the camo rank, promotes them live (and grants one the rank at spawn), then checks every camo
# slot wears its veterancy material. Prints the RTS_VCT lines; the last one is "RTS_VCT RESULT PASS|FAIL ...".
# Usage: run_veterancy_camo_test.sh [ClassPath;ClassPath...] [map] [X,Y]
UNITS=$1
MAP=${2:-/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall}
AT=${3:-16796,-15808}
EDITOR=${RTS_EDITOR:-/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe}
LOG=D:/UE5Projects/RTS_Survival/Saved/Logs/VeterancyCamoTest.log
ARGS=(-VeterancyCamoTest "-VCTAt=$AT")
if [ -n "$UNITS" ]; then
  ARGS+=("-VCTUnits=$UNITS")
fi
MSYS_NO_PATHCONV=1 timeout 1200 "$EDITOR" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" "$MAP" -game -unattended -nop4 \
  -nosound -RenderOffscreen -windowed -ResX=1280 -ResY=720 -DisablePlugins=Fab -benchmark -fps=30 \
  "${ARGS[@]}" "-abslog=$LOG" > /dev/null 2>&1
echo "exit $?"
grep "RTS_VCT" "$LOG" | sed 's/^.*LogRTSVeterancyCamoTest: Display: //'

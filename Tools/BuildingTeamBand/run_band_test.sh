#!/usr/bin/env bash
# Headless check of the team colour band in the real game code, no graphics card (UBxpTeamBandTestSubsystem).
# usage: run_band_test.sh <test_list.txt from make_manifest.py> <log file> [picture folder] ; full Windows paths
export MSYS_NO_PATHCONV=1
RENDER="-nullrhi"; [ -n "${3:-}" ] && RENDER="-RenderOffscreen -windowed -ResX=1600 -ResY=900 -BxpBandPictures=$3"
timeout 900 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -game $RENDER \
  -unattended -nosound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding \
  "-BxpTeamBandTest=$1" -BxpBandAnchorX=-2642 -BxpBandAnchorY=-4082 "-abslog=$2" > /dev/null 2>&1
echo "PASS $(grep -c 'RTS_BXPBAND_TEST CHECK PASS' "$2")"
grep -oE "RTS_BXPBAND_TEST (CHECK FAIL|RESULT).*" "$2"

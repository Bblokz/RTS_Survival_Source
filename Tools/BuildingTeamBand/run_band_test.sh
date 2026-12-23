#!/usr/bin/env bash
# Headless check of the team colour band in the real game code, no graphics card (UBxpTeamBandTestSubsystem).
# usage: run_band_test.sh <test_list.txt from make_manifest.py> <log file> [picture folder] ; full Windows paths
# EDITOR_EXE=UnrealEditor-Win64-DebugGame-Cmd.exe runs the DebugGame editor; EXTRA="..." adds switches.
export MSYS_NO_PATHCONV=1
RENDER="-nullrhi"; [ -n "${3:-}" ] && RENDER="-RenderOffscreen -windowed -ResX=1600 -ResY=900 -BxpBandPictures=$3"
timeout ${LIMIT:-900} "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/${EDITOR_EXE:-UnrealEditor-Cmd.exe}" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -game $RENDER $EXTRA \
  -unattended -nosound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding \
  "-BxpTeamBandTest=$1" -BxpBandAnchorX=-2642 -BxpBandAnchorY=-4082 "-abslog=$2" > /dev/null 2>&1
echo "PASS $(grep -c 'RTS_BXPBAND_TEST CHECK PASS' "$2")"
grep -oE "RTS_BXPBAND_TEST (CHECK FAIL|RESULT).*" "$2"

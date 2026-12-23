#!/usr/bin/env bash
# Headless game test of the shell holes on the four Breakthrough buildings (UNomadicHolesTestSubsystem), no graphics card.
# usage: run_holes_test.sh <log file, Windows path>
export MSYS_NO_PATHCONV=1
CB=/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints
CLASSES=""
for n in CommCenter MetalVault GammaFacility Airbase; do CLASSES="$CLASSES,$CB/Breakthrough$n/BF_${n}_Truck.BF_${n}_Truck_C"; done
timeout ${LIMIT:-400} "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/${EDITOR_EXE:-UnrealEditor-Win64-DebugGame-Cmd.exe}" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -game -nullrhi \
  -unattended -nosound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding \
  -NomadicHolesValidate "-NomadicHolesClasses=${CLASSES#,}" -NomadicHolesAttachments=1,0,1,4 -NomadicHolesAnchorX=-2642 -NomadicHolesAnchorY=-4082 "-abslog=$1" > /dev/null 2>&1
grep -oE "RTS_NOMADHOLES_TEST (CHECK|RESULT|INFO).*" "$1"

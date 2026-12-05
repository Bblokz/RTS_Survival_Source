#!/usr/bin/env bash
# Builds the infantry selection ring materials and applies them to RTS_BP_SquadUnit (throwaway headless editor).
set -u
PROJECT_DIR="/d/UE5Projects/RTS_Survival"
EDITOR="${UE_EDITOR:-/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe}"
OUT_DIR="$PROJECT_DIR/Saved/SelectionDecals"
SCRIPT="$PROJECT_DIR/Source/Tools/SelectionDecals/build_infantry_selection_decals.py"
TEST_MAP="/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall"
mkdir -p "$OUT_DIR"
MSYS_NO_PATHCONV=1 timeout 900 "$EDITOR" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" \
	-ExecutePythonScript="$(cygpath -m "$SCRIPT")" -unattended -nullrhi -nosplash -NoLiveCoding \
	-DisablePlugins=Fab,BpGeneratorUltimate \
	"-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=$TEST_MAP" \
	"-ini:EditorPerProjectUserSettings:[/Script/UnrealEd.EditorLoadingSavingSettings]:bAutoSaveEnable=False" \
	-log -abslog="$(cygpath -m "$OUT_DIR/build.log")" >/dev/null 2>&1
echo "exit $?"
grep -a -E "INFSEL|LogPython: Error|Error saving|Error Code 32" "$OUT_DIR/build.log" | sed 's/.*INFSEL /INFSEL /'

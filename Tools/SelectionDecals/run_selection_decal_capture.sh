#!/usr/bin/env bash
# Infantry selection rings as the game camera sees them (throwaway headless editor, renders, quits).
# Usage: run_selection_decal_capture.sh [case-name]   -> Saved/SelectionDecals/<case>_{close,mid,far}.png
set -u
PROJECT_DIR="/d/UE5Projects/RTS_Survival"
EDITOR="${UE_EDITOR:-/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe}"
OUT_DIR="$PROJECT_DIR/Saved/SelectionDecals"
SCRIPT="$PROJECT_DIR/Source/Tools/SelectionDecals/selection_decal_capture.py"
TEST_MAP="/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall"
mkdir -p "$OUT_DIR"
export SELDECAL_CASE="${1:-current}"
MSYS_NO_PATHCONV=1 timeout 900 "$EDITOR" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" \
	-ExecCmds="py $(cygpath -m "$SCRIPT")" -unattended -nosplash -NoLiveCoding \
	-DisablePlugins=Fab,BpGeneratorUltimate -windowed -ResX=1280 -ResY=720 \
	"-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=$TEST_MAP" \
	"-ini:EditorPerProjectUserSettings:[/Script/UnrealEd.EditorLoadingSavingSettings]:bAutoSaveEnable=False" \
	-log -abslog="$(cygpath -m "$OUT_DIR/${SELDECAL_CASE}.log")" >/dev/null 2>&1
echo "exit $?"
grep -a "SELDECAL" "$OUT_DIR/${SELDECAL_CASE}.log" | sed 's/.*SELDECAL /SELDECAL /'

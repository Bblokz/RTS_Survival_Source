#!/usr/bin/env bash
# Runs -AircraftVtolEnginesValidate offscreen (each drop plane lands at the anchor and flies off) with pictures.
# Usage: run_vtol_test.sh <Development|DebugGame> [label] [extra args, e.g. -AircraftVtolOnly=Pe8Transport]
set -u
CONFIG="${1:-Development}"; LABEL="${2:-vtol}"; shift 2 || shift $#
BIN=/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64
EDITOR="$BIN/UnrealEditor-Cmd.exe"; [ "$CONFIG" = DebugGame ] && EDITOR="$BIN/UnrealEditor-Win64-DebugGame-Cmd.exe"
OUT=/d/UE5Projects/RTS_Survival/Saved/RadixiteVTOL/$LABEL; mkdir -p "$OUT"; rm -f "$OUT"/*.png
LOG="$OUT/test.log"
MSYS_NO_PATHCONV=1 timeout 900 "$EDITOR" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" \
	/Game/RTS_Survival/Maps/UnitTests/UT_Nomadics -game -unattended -nosound -RenderOffscreen -windowed \
	-ResX=1280 -ResY=720 -AircraftVtolEnginesValidate -AircraftTestAnchor=-14909,-9709 \
	-AircraftVtolCapture="$(cygpath -m "$OUT")" "$@" -log -abslog="$(cygpath -m "$LOG")" >/dev/null 2>&1
echo "== $LABEL (exit $?)"
grep -E "RTS_AIRCRAFT_TEST (CHECK|RESULT|VTOL_POSE)|UAircraftVtolEngines|LogExit" "$LOG" | sed 's/^.*RTS_AIRCRAFT_TEST //' | cut -c1-260 | head -80
ls "$OUT"/*.png 2>/dev/null | wc -l

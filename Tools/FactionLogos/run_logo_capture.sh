#!/usr/bin/env bash
# Pictures the faction flags and logos with and without a team color (offscreen, needs the GPU).
# Waits for its turn in the shared queue (run_locked.py), so builds do not find the game DLL in use.
# Usage: run_logo_capture.sh [list file] [output folder]
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${2:-D:/UE5Projects/RTS_Survival/Saved/FactionLogos/captures}"
export EXPOSURE_BIAS="${EXPOSURE_BIAS:-2.0}"
CONFIG=(); case "$UE_CMD" in *DebugGame*) CONFIG=(--debuggame);; esac
E:/Python11/python.exe "$HERE/../ParisMap/run_locked.py" gpu faction-logos "${CONFIG[@]}" -- \
	"C:/Program Files/Git/bin/bash.exe" "$HERE/../UnitPortraits/run_capture.sh" "${1:-$HERE/logo_capture.txt}" "$OUT" -UnitPortraitShots=0 -UnitPortraitFixedExposure

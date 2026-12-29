#!/usr/bin/env bash
# Copyright (C) Bas Blokzijl - All rights reserved.
# Git Bash. One disposable DebugGame match. The lock ends before Pillow runs.
set -eu
export MSYS_NO_PATHCONV=1
root=D:/UE5Projects/RTS_Survival
tools="$root/Source/Tools"
sheet="$tools/MoveStartSmoke/match_sheet.py"
lock="$tools/ParisMap/run_locked.py"
engine=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64
mode=${1:-gpu}
stamp=$(date +%Y%m%d_%H%M%S)_$$
rc=0
case "$mode" in
  gpu|null)
    kind=gpu
    if [ "$mode" = null ]; then kind=ue; fi
    out="$root/Saved/MoveStartSmoke/match/${stamp}_$mode"
    mkdir -p "$out"
    echo "Output $out"
    python -B "$lock" "$kind" move-start-smoke --debuggame -- python -B "$sheet" launch "$out" "$mode" || rc=$?
    ;;
  lan)
    label=MoveStartSmoke_$stamp
    out="$root/Saved/Multiplayer/$label"
    mkdir -p "$out"
    python -B "$lock" ue move-start-lan --debuggame -- "C:/Program Files/Git/bin/bash.exe" "$tools/MoveStartSmoke/lan.sh" "$out" || rc=$?
    ;;
  *) echo "Usage: bash match.sh [gpu|null|lan]" >&2; exit 2 ;;
esac
if [ "$rc" = 75 ]; then exit 75; fi
report=0
python -B "$sheet" "$mode" "$out" || report=$?
if [ "$rc" != 0 ]; then exit "$rc"; fi
exit "$report"

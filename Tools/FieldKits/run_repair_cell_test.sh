#!/usr/bin/env bash
# Runs UFieldKitRepairCellTestSubsystem on RTS_ToCopySmall (Docs/Units/FieldKit_RadixRepairCell.md).
# Usage: run_repair_cell_test.sh [dump|capture]
#   (none)   -FieldKitRepairCellValidate: research the kit, check the cell on every vehicle, hit them, check the repair.
#   dump     -FieldKitRepairCellDump: list vehicle classes + subtypes and every host's runtime meshes, then quit.
#   capture  validate and render offscreen; 3 pictures per vehicle in Saved/FieldKits/RepairCell/Capture
#            (check nvidia-smi first: a render run needs ~2 GB of GPU memory).
# Hold Saved/AgentLocks/debuggame_build.lockdir while it runs (it loads the DebugGame DLL).
set -u
MAP="${MAP:-/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall}"
ENGINE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
OUT="D:/UE5Projects/RTS_Survival/Saved/FieldKits/RepairCell"
MODE=(-FieldKitRepairCellValidate)
RENDER=(-nullrhi)
LOG="$OUT/RepairCellTest.log"
case "${1:-}" in
  dump)
    MODE=(-FieldKitRepairCellDump)
    LOG="$OUT/RepairCellDump.log" ;;
  capture)
    RENDER=(-RenderOffscreen -windowed -ResX=1280 -ResY=720 "-ExecCmds=r.TextureStreaming 0" -FKCapture="$OUT/Capture")
    LOG="$OUT/RepairCellCapture.log" ;;
esac
mkdir -p "$OUT"
MSYS_NO_PATHCONV=1 "$ENGINE" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" "$MAP" \
  -game -unattended -nosound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -benchmark -fps=30 "${RENDER[@]}" \
  "${MODE[@]}" -abslog="$LOG"
echo "exit=$? log=$LOG"
grep -E "RTS_REPAIRCELL_TEST (CHECK FAIL|RESULT|research|START)" "$LOG"

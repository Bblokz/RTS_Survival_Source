#!/usr/bin/env bash
# Measures the UI cost of the main game HUD (UUISnapshotSubsystem with -UiPerf, offscreen -game run with a GPU).
# Usage: run_ui_perf.sh <name> <height 1080|1440|2160> "<variants>" [extra switches]
#   variants: "name:command&command|name:command", measured alternately inside the run; the first is the normal game.
#   MAP=/Game/... (default: Test_TrainingUI)   BIN=DebugGame (default) | Development   DELAY=35 (nomadic trucks finish)
# Output: Saved/UiPerf/<name>/ (profile.csv, <state>_tree.csv, screenshots), log Saved/Logs/UiPerf_<name>.log
# Report: python ui_perf_report.py <name>
set -u
NAME="$1"; HEIGHT="$2"; VARIANTS="$3"; shift 3
case "$HEIGHT" in 1080) WIDTH=1920;; 1440) WIDTH=2560;; 2160) WIDTH=3840;; *) echo "bad height"; exit 2;; esac
MAP="${MAP:-/Game/RTS_Survival/Maps/UnitTests/Test_TrainingUI}"
BINARIES="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64"
EXE="$BINARIES/UnrealEditor-Win64-DebugGame-Cmd.exe"
if [ "${BIN:-DebugGame}" = "Development" ]; then EXE="$BINARIES/UnrealEditor-Cmd.exe"; fi
LOG="D:/UE5Projects/RTS_Survival/Saved/Logs/UiPerf_$NAME.log"
MSYS_NO_PATHCONV=1 "$EXE" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" "$MAP" \
  -game -unattended -nosound -nosplash -RenderOffscreen -windowed -ResX="$WIDTH" -ResY="$HEIGHT" -NoLoadingScreen \
  -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate \
  -ExecCmds="r.SetRes ${WIDTH}x${HEIGHT}w, r.VSync 0, t.MaxFPS 0, r.GPUCsvStatsEnabled 1" \
  -UISnapshot -UISnapshotHeight="$HEIGHT" -UISnapshotFinishTruckAnims -UISnapshotControlGroups \
  -UISnapshotPreviewMissions -UISnapshotDelay="${DELAY:-35}" \
  -UiPerf -UiPerfName="$NAME" -UiPerfVariants="$VARIANTS" -abslog="$LOG" "$@"
echo "exit=$?"
grep -E "UIPERF|Fatal error|Ensure condition" "$LOG" | sed 's/.*UIPERF/UIPERF/' | sort -u

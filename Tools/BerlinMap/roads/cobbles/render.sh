#!/usr/bin/env bash
# Run from Git Bash on the review machine. Usage: bash render.sh [tag]
set -euo pipefail

cd /d/UE5Projects/RTS_Survival/Saved/CobbleDepth
root_win=D:/UE5Projects/RTS_Survival
work_win="$root_win/Saved/CobbleDepth"
tag=${1:-r3}
[[ "$tag" =~ ^[A-Za-z0-9_-]+$ ]] || { echo "Use letters, numbers, underscores or dashes for the tag." >&2; exit 2; }

until mkdir render.lock 2>/dev/null; do sleep 5; done
trap 'rmdir render.lock' EXIT

export MSYS_NO_PATHCONV=1
export MSYS2_ARG_CONV_EXCL='*'
export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1
export COBBLE_RUN_TAG="$tag"
status=$(powershell.exe -NoProfile -Command "\$ErrorActionPreference='Stop'; & '$root_win/Source/Tools/AgentEditor/status.ps1'")
printf '%s\n' "$status"
if [[ "$status" == *HANDS_OFF* ]]; then
    echo "Cobble test paused by editor status." >&2
    exit 2
fi

log="$tag.log"
set +e
python ../../Source/Tools/ParisMap/run_locked.py gpu cobble-depth -- \
    D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe \
    "$root_win/RTS_Survival.uproject" \
    "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=${START_MAP:-/Engine/Maps/Entry}" \
    "-ini:EditorPerProjectUserSettings:[/Script/UnrealEd.EditorLoadingSavingSettings]:bAutoSaveEnable=False" \
    "-ExecCmds=py $work_win/${SHOT_SCRIPT:-render_cobbles.py}" \
    -RenderOffscreen -d3d12 -forcelogflush -unattended -nosplash -nosound -DisablePlugins=Fab,BpGeneratorUltimate \
    -NoLiveCoding -corelimit=4 "-abslog=$work_win/$log" > "$tag.queue.txt" 2>&1
result=$?
set -e

if [[ -f "$log" ]]; then
    grep -aE 'RENDER (SHADER|GPU|DONE|FAILED)|Traceback|LogPython: Error|Failed to compile|Fatal' "$log" | cut -c1-300 | tail -75 || true
fi
if (( result != 0 )); then
    tail -25 "$tag.queue.txt"
    exit "$result"
fi
if [[ -n "${SHOT_SCRIPT:-}" ]]; then grep -aE 'RENDER' "$log" | cut -c1-200; grep -aq 'RENDER MAP DONE' "$log"; exit $?; fi
if ! grep -aq 'RENDER GPU DONE' "$log" || ! grep -aq 'RENDER DONE 60 images' "$log"; then
    echo "Render did not complete. Check $log and $tag.queue.txt." >&2
    exit 1
fi

python sheet.py --shots "shots/$tag"

#!/usr/bin/env bash
# Run one crew escape anim script in a throwaway full (GPU) editor on the small unit test map, holding the shared
# render lock (Saved/CrewEscape/render.lock, mkdir is atomic). The script must quit the editor itself; a timeout
# kills only the editor this script started.
#   bash run_full_editor.sh <script.py> [timeout_seconds]
set -u
HERE="$(cd "$(dirname "$0")" && pwd -W 2>/dev/null || pwd)"
SCRIPT="$HERE/$1"
LIMIT="${2:-1500}"
PROJECT=D:/UE5Projects/RTS_Survival
EDITOR="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe"
LOCK="$PROJECT/Saved/CrewEscape/render.lock"
LOG="$PROJECT/Saved/CrewEscape/Anims/$(basename "$1" .py)_editor.log"

# Never start a GPU editor while the card is nearly full: an OOM can take down other sessions' editors.
for i in $(seq 1 60); do
  FREE=$(nvidia-smi --query-gpu=memory.free --format=csv,noheader,nounits | head -1 | tr -d ' ')
  [ "${FREE:-0}" -ge 3500 ] && break
  echo "only ${FREE} MiB GPU memory free, waiting..."; sleep 30
done
[ "${FREE:-0}" -ge 3500 ] || { echo "GPU stays busy, giving up"; exit 3; }
echo "GPU free ${FREE} MiB"
until mkdir "$LOCK" 2>/dev/null; do
  echo "render lock held by someone else, waiting..."; sleep 30
done
trap 'rmdir "$LOCK" 2>/dev/null' EXIT
echo "lock taken; running $SCRIPT"
timeout "$LIMIT" "$EDITOR" "$PROJECT/RTS_Survival.uproject" \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" \
  -RenderOffscreen -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding \
  -ExecCmds="py $SCRIPT" -log -abslog="$LOG" > /dev/null 2>&1
echo "editor exit $?"

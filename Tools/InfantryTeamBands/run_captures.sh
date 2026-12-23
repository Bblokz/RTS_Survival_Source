#!/usr/bin/env bash
# In-game pictures of the soldiers' bands, offscreen: writes the lists and takes all.txt (close) and far.txt (game size).
# Waits for the shared render lock (never removes someone else's) and until the graphics card has 7 GB free.
# Usage: run_captures.sh [all far]   Pictures: Saved/InfantryTeamBands/cap/<list>/<name>/
set -u
export UE_CMD="${UE_CMD:-D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe}"
P=D:/UE5Projects/RTS_Survival; W=$P/Saved/InfantryTeamBands; LOCK=$P/Saved/TeamColorDesigns/.render_lock
HERE="$(cd "$(dirname "$0")" && pwd)"
python "$HERE/make_capture_lists.py" || exit 1
[ -n "${EXTRA:-}" ] && tr -d "\r" < "$EXTRA" >> "$W/all.txt"  # lines of another capture list, to share one run
for i in $(seq 1 3600); do mkdir "$LOCK" 2>/dev/null && break; [ "$i" = 3600 ] && { echo "lock still held after an hour, gave up"; exit 1; }; sleep 1; done
trap 'rmdir "$LOCK"' EXIT
python -c "import sys; sys.path.insert(0, sys.argv[1]); import infcamo; infcamo.wait_for_quiet_baseline()" "$HERE/../InfantryVetCamo"
for i in $(seq 1 1800); do
  [ "$(nvidia-smi --query-gpu=memory.free --format=csv,noheader,nounits)" -gt 7000 ] && break
  [ "$i" = 1800 ] && { echo "graphics card stayed full for half an hour, gave up"; exit 1; }; sleep 1
done
echo "start $(date +%T)"
[ $# = 0 ] && set -- all far
for l in "$@"; do
  extra=(); [ "$l" = far ] && extra=(-UnitPortraitFraming=4)
  EXPOSURE_BIAS=2.0 bash "$HERE/../UnitPortraits/run_capture.sh" "$W/$l.txt" "$W/cap/$l" \
    -UnitPortraitShots=0 -UnitPortraitRtsView -UnitPortraitFixedExposure "${extra[@]}" 2>&1 | tail -2 | cut -c1-200
  cp "$P/Saved/Logs/UnitPortraits.log" "$W/cap_$l.log"
  echo "$l done $(date +%T), pictures: $(find "$W/cap/$l" -name '*.png' | wc -l), material errors: $(grep -cE 'Failed to compile|LogMaterial: Error|shader compile error' "$W/cap_$l.log")"
done

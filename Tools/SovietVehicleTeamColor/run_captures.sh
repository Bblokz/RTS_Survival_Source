#!/usr/bin/env bash
# In-game pictures of the Guards chevron, offscreen: before, blue or rest (make_lists.py), or far at game size. Waits for the shared render lock (one
# render at a time across sessions; never removes someone else's) and for a quiet SP baseline. Usage: run_captures.sh <list> ...
set -u
# DebugGame, so the pictures do not lock the Development DLL while someone builds it.
export UE_CMD="${UE_CMD:-D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe}"
P=D:/UE5Projects/RTS_Survival; LOCK=$P/Saved/TeamColorDesigns/.render_lock
HERE="$(cd "$(dirname "$0")" && pwd)"
for i in $(seq 1 3600); do mkdir "$LOCK" 2>/dev/null && break; [ "$i" = 3600 ] && { echo "lock still held after an hour or more, gave up"; exit 1; }; sleep 1; done
trap 'rmdir "$LOCK"' EXIT
python -c "import sys; sys.path.insert(0, sys.argv[1]); import infcamo; infcamo.wait_for_quiet_baseline()" "$HERE/../InfantryVetCamo"
echo "lock taken $(date +%T)"
[ $# = 0 ] && set -- blue rest
for l in "$@"; do
  extra=(); [ "$l" = far ] && extra=(-UnitPortraitFraming=4)
  EXPOSURE_BIAS=2.0 bash "$HERE/../UnitPortraits/run_capture.sh" "$P/Saved/SovietVehicleTeamColor/$l.txt" "$P/Saved/SovietVehicleTeamColor/cap/$l" \
    -UnitPortraitShots=0 -UnitPortraitRtsView -UnitPortraitFixedExposure "${extra[@]}" 2>&1 | tail -3
  cp "$P/Saved/Logs/UnitPortraits.log" "$P/Saved/SovietVehicleTeamColor/cap_$l.log"
  echo "$l done $(date +%T), pictures: $(find "$P/Saved/SovietVehicleTeamColor/cap/$l" -name '*.png' | wc -l), material errors: $(grep -cE 'Failed to compile|LogMaterial: Error|shader compile error' "$P/Saved/SovietVehicleTeamColor/cap_$l.log")"
done

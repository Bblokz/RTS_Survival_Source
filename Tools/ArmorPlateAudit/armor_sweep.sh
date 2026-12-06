#!/usr/bin/env bash
# Finds armour boxes that misread hits on every vehicle: lists all ATankMaster Blueprints, audits them in one offscreen
# game run and writes a ranked report plus a draft what-if of box fixes (Saved/ArmorAudit/<TAG>_report.md and
# <TAG>_whatif.txt). Test the draft with WHATIF=<file>: the report then compares each vehicle with its @whatif copy.
# Usage: armor_sweep.sh [extra UE switches...]
#   TAG=name            report and log name (default Sweep)
#   LIST=<file>         class paths to audit (default: all_vehicles.txt, regenerated when REFRESH_LIST=1 or missing)
#   WHATIF=<file>       what-if file to test (e.g. a trimmed copy of the draft)
#   ENGINE=<exe>        editor binary (default: the DebugGame editor)
set -eu
HERE="$(cd "$(dirname "$0")" && pwd -W 2>/dev/null || pwd)"
PROJECT="${PROJECT:-D:/UE5Projects/RTS_Survival/RTS_Survival.uproject}"
export ENGINE="${ENGINE:-D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe}"
TAG="${TAG:-Sweep}"
OUT="D:/UE5Projects/RTS_Survival/Saved/ArmorAudit"
LIST="${LIST:-$HERE/all_vehicles.txt}"
mkdir -p "$OUT"
if [ "${REFRESH_LIST:-0}" = "1" ] || [ ! -f "$LIST" ]; then
  MSYS_NO_PATHCONV=1 "$ENGINE" "$PROJECT" -run=pythonscript -script="$HERE/list_tank_classes.py $LIST" \
    -nullrhi -DisablePlugins=Fab -unattended -nosplash > /dev/null 2>&1 || true
  echo "vehicles listed: $(grep -c '^/' "$LIST")"
fi
EXTRA=()
if [ -n "${WHATIF:-}" ]; then EXTRA+=("-ArmorPlateAuditWhatIf=$WHATIF"); fi
LIST="$LIST" TAG="$TAG" "$HERE/run_armor_audit.sh" -nullrhi "${EXTRA[@]}" "$@" > /dev/null 2>&1 || true
LOG="D:/UE5Projects/RTS_Survival/Saved/Logs/ArmorPlateAudit_${TAG}.log"
python "$HERE/armor_audit_report.py" "$LOG" "$OUT/${TAG}_report.md" "$OUT/${TAG}_whatif.txt"

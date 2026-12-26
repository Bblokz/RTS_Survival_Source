#!/bin/bash
# run_cost.sh   GPU cost of the fires, the smoke and the ground fog on a QUIET PC (no other Unreal, best right after a restart).  About 12 minutes, two turns.
# Three maps from run_prepare.sh: everything, without the ground fog, nothing of mine.  Order 1 2 3 3 2 1.  Result: Saved/Paris/atmo/cost.txt
export MSYS_NO_PATHCONV=1 BIN=DebugGame
R=D:/UE5Projects/RTS_Survival; A=$R/Source/Tools/ParisMap/atmosphere; M=/Game/RTS_Survival/Maps/COOP; P=$R/Source/Tools/PerfAudit/run_gpu_probe.sh
if [ "$1" = part ]; then shift; for m in "$@"; do bash $P PAtmoCost_${m%%:*} $M/${m#*:} "-PerfProbeViews=$CAMS" -PerfProbeFov=90 -PerfProbeRepeats=3 -PerfProbeFrames=150 -PerfProbeWarmup=240 | grep "exit=\|RESULT"; done; exit 0; fi
for n in TMP_ParisAtmo TMP_ParisAtmoNF TMP_ParisAtmo0; do [ -f $R/Content/RTS_Survival/Maps/COOP/$n.umap ] || { echo "no $n.umap: run run_prepare.sh first"; exit 1; }; done
export CAMS="$(python $A/atmo_cost_views.py | sed -n 1p);900,11620,3920,-58,-90"; rm -f $R/Saved/Logs/PerfProbe_PAtmoCost_*.log
SH="$(cygpath -m "$(command -v bash)")"
python $R/Source/Tools/ParisMap/run_locked.py quiet paris-atmosphere --wait 240 -- "$SH" $A/run_cost.sh part 1:TMP_ParisAtmo 2:TMP_ParisAtmoNF 3:TMP_ParisAtmo0 || exit 1
python $R/Source/Tools/ParisMap/run_locked.py quiet paris-atmosphere --wait 240 -- "$SH" $A/run_cost.sh part 4:TMP_ParisAtmo0 5:TMP_ParisAtmoNF 6:TMP_ParisAtmo || exit 1
python $A/atmo_cost.py

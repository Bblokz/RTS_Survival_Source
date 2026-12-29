#!/bin/bash
# run_cost.sh <tag>   frame cost of the saved map, 11 views x 5 modes (req/cost_mode.py), quiet machine. Result <tag>/cost.txt
export MSYS_NO_PATHCONV=1 VELBERT_TAG=$1; T=D:/UE5Projects/RTS_Survival/Source/Tools; H=$T/VelbertMap/terrain; W=V:/RR_Velbert/terrain/$1; mkdir -p $W
CFG=--debuggame; BIN=DebugGame; [ -n "$VELBERT_DEV" ] && { CFG=""; BIN=Development; }
V=""; for m in all noliving nohaze nodecals dark; do V="$V|py $H/req/cost_mode.py $m"; done
echo "BIN=$BIN RES=1920x1080 bash $T/PerfAudit/run_gpu_probe.sh VEL_TER_cost /Game/RTS_Survival/Maps/GerMissions/Ger_Velbert '-PerfProbeViews=$(python $H/cost_views.py)' '-PerfProbeVariants=${V#|}' -PerfProbeFov=90 -PerfProbeRepeats=3 -PerfProbeWarmup=200 -PerfProbeFrames=120" > $W/cost_job.sh
python $H/quiet_when_free.py ${2:-60} $CFG -- "$(cygpath -m "$(command -v bash)")" $W/cost_job.sh > $W/cost_raw.txt 2>&1
x=$?; echo "exit $x"; [ $x = 0 ] || { echo "NO MEASUREMENT: the job did not run ($(tail -1 $W/cost_raw.txt))" | tee $W/cost.txt; exit $x; }     # else the report of the run before is read with the wrong view names
python $H/cost_views.py $1 | tee $W/cost.txt; n=$(grep -c "cost mode ERROR" D:/UE5Projects/RTS_Survival/Saved/Logs/PerfProbe_VEL_TER_cost.log); [ "$n" = 0 ] || echo "NOT VALID: $n mode calls failed, see the log" | tee -a $W/cost.txt

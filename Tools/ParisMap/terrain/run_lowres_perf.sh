#!/bin/bash
# run_lowres_perf.sh <tag>   is the render thread busy or does it wait for the card?  Paris 01, 05, 20 at 100 % and at 25 % screen percentage.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools; W=$R/Saved/Paris/terrain/$1; mkdir -p $W
CAMS=$(PARIS_VIEWS="01 05 20" python $T/ParisMap/terrain/paris_views.py | sed -n 1p)
echo "bash $T/PerfAudit/run_gpu_probe.sh ParisLR_$1 /Game/RTS_Survival/Maps/COOP/Coop_Paris '-PerfProbeViews=$CAMS' '-PerfProbeVariants=r.ScreenPercentage 100|r.ScreenPercentage 25' -PerfProbeFov=90 -PerfProbeRepeats=2 -PerfProbeFrames=120 -PerfProbeWarmup=60" > $W/lowres_job.sh
python $T/ParisMap/run_locked.py gpu paris-terrain -- "$(cygpath -m "$(command -v bash)")" $W/lowres_job.sh > $W/lowres_raw.txt 2>&1
sed 's/.*RTS_PERF_PROBE //' $R/Saved/Logs/PerfProbe_ParisLR_$1.log | grep "^step view" | cut -c1-170 | sort -u | tee $W/lowres_perf.txt

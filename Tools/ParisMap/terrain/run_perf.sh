#!/bin/bash
# run_perf.sh <tag>   frame cost of the saved map in the real game, 1920 x 1080, Epic: pictures 01, 05, 09, 20, then with one thing off each time.
# Berlin's opening view is measured the same way for comparison (its map is only loaded).  Result: Saved/Paris/terrain/<tag>/perf.txt
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools; W=$R/Saved/Paris/terrain/$1; mkdir -p $W
on() { local s="ShowFlag.DynamicShadows 1&ShowFlag.Decals 1&ShowFlag.Translucency 1&ShowFlag.InstancedStaticMeshes 1"; [ -n "$1" ] && s=${s/ShowFlag.$1 1/ShowFlag.$1 0}; echo -n "$s"; }
V="$(on)|$(on DynamicShadows)|$(on Decals)|$(on Translucency)|$(on InstancedStaticMeshes)"
cat > $W/perf_job.sh <<EOF
bash $T/PerfAudit/run_gpu_probe.sh Paris_$1 /Game/RTS_Survival/Maps/COOP/Coop_Paris '-PerfProbeViews=-12800,30124,4200,-58,-90;13800,6421,4600,-55,-90;-13800,21624,4200,-58,-90;0,0,52000,-89.9,0' '-PerfProbeVariants=$V' -PerfProbeFov=90 -PerfProbeRepeats=2 -PerfProbeFrames=90 -PerfProbeWarmup=40
bash $T/PerfAudit/run_gpu_probe.sh Berlin_$1 /Game/RTS_Survival/Maps/GerMissions/Ger_Berlin -PerfProbeRepeats=2 -PerfProbeFrames=90 -PerfProbeWarmup=40
EOF
python $T/ParisMap/run_locked.py gpu paris-terrain -- "$(cygpath -m "$(command -v bash)")" $W/perf_job.sh > $W/perf_raw.txt 2>&1
grep "summary\|RESULT\|step view\|exit=" $W/perf_raw.txt $R/Saved/Logs/PerfProbe_Paris_$1.log | sed 's/.*RTS_PERF_PROBE //' | cut -c1-260 | sort -u > $W/perf.txt
cat $W/perf.txt

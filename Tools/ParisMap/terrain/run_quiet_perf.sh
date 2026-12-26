#!/bin/bash
# run_quiet_perf.sh <tag>   frame cost with nothing else running on the PC (run_locked.py quiet): Paris 01, 05, 09, 10, 20 and Berlin's opening view,
# 1920 x 1080, Epic ("scalability 3").  Second variant: without the draw event names that the probe switches on, they cost render thread time.
# Result: Saved/Paris/terrain/<tag>/quiet_perf.txt
export MSYS_NO_PATHCONV=1
. D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain/own_settings.sh perf
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools; W=$R/Saved/Paris/terrain/$1; mkdir -p $W
CAMS=$(python - <<PY
import subprocess
a, b = subprocess.run(["python", "$T/ParisMap/terrain/paris_views.py"], capture_output=True, text=True).stdout.splitlines()[:2]
print(";".join(c for c, n in zip(a.split(";"), b.split()) if n[:2] in ("01", "05", "09", "10", "20")))
PY
)
V="r.ShowMaterialDrawEvents 1&r.EmitMeshDrawEvents 1|r.ShowMaterialDrawEvents 0&r.EmitMeshDrawEvents 0"
cat > $W/quiet_job.sh <<EOF
bash $T/PerfAudit/run_gpu_probe.sh ParisQ_$1 /Game/RTS_Survival/Maps/COOP/Coop_Paris '-PerfProbeViews=$CAMS' '-PerfProbeVariants=$V' -PerfProbeFov=90 '$GUS' -PerfProbeRepeats=3 -PerfProbeFrames=120 -PerfProbeWarmup=60
bash $T/PerfAudit/run_gpu_probe.sh BerlinQ_$1 /Game/RTS_Survival/Maps/GerMissions/Ger_Berlin '-PerfProbeVariants=$V' '$GUS' -PerfProbeRepeats=3 -PerfProbeFrames=120 -PerfProbeWarmup=60
EOF
python $T/ParisMap/run_locked.py quiet paris-terrain --wait 240 -- "$(cygpath -m "$(command -v bash)")" $W/quiet_job.sh > $W/quiet_raw.txt 2>&1
for m in Paris Berlin; do echo "== $m"; sed 's/.*RTS_PERF_PROBE //' $R/Saved/Logs/PerfProbe_${m}Q_$1.log | grep "^step view" | cut -c1-150 | sort -u; done > $W/quiet_perf.txt
grep "exit=\|run_locked" $W/quiet_raw.txt >> $W/quiet_perf.txt; cat $W/quiet_perf.txt

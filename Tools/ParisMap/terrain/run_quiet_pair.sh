#!/bin/bash
# run_quiet_pair.sh <tag> <trial.umap>   frame cost of the saved map next to an unsaved build, in turns old, new, old, new in the same quiet slot, with a list of what else runs (views as run_quiet_perf.sh, plus 06, 11 and the edges 31-33); the pictures land in Saved/PerfAudit/Shots/ParisOld_<tag>_1_view<N>.png
# PARIS_BEFORE=1: the given file is the map from BEFORE the saved one; "Old" is then the file and "New" the saved map
# PARIS_ORDER="New Old" turns the order round.  PARIS_KIND=gpu: does not wait for an empty PC (that blocks every other job meanwhile); then only the difference between the two maps counts
export MSYS_NO_PATHCONV=1
. D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain/own_settings.sh perf
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools; W=$R/Saved/Paris/terrain/$1; mkdir -p $W
COPY=$R/Content/ParisTerrainTmp/TMP_Paris_perf.umap      # the job puts it there only when it has the machine
[ -f $COPY ] && { echo "STOP: a copy is still there"; exit 1; }
trap 'rm -f "$COPY"; rmdir $R/Content/ParisTerrainTmp' EXIT      # a cook would take the folder along
CAMS=$(python - <<PY
import subprocess
a, b = subprocess.run(["python", "$T/ParisMap/terrain/paris_views.py"], capture_output=True, text=True).stdout.splitlines()[:2]
print(";".join(c for c, n in zip(a.split(";"), b.split()) if n[:3] in ("01_", "05_", "06_", "09_", "10_", "11_", "12_", "31_", "32_", "33_")))
PY
)
P="'-PerfProbeViews=$CAMS' '-PerfProbeVariants=r.ShowMaterialDrawEvents 0&r.EmitMeshDrawEvents 0' -PerfProbeFov=90 '$GUS' -PerfProbeRepeats=2 -PerfProbeFrames=100 -PerfProbeWarmup=60"
cat > $W/quiet_job.sh <<EOF
[ "\$(grep -c shield-rails-ship $R/Saved/Paris/locks/build.owner 2>/dev/null)" = 1 ] && { echo "STOP: a Shipping build runs, nothing goes under Content"; exit 1; }
who() { echo "== others \$1 \$(date +%H:%M:%S)"; nvidia-smi --query-gpu=utilization.gpu,memory.used --format=csv,noheader
  powershell -NoProfile -Command "'cpu ' + (Get-CimInstance Win32_Processor).LoadPercentage + ' %, free GB ' + [math]::Round((Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory/1MB,1); Get-Process | Where-Object { \\\$_.ProcessName -match 'UnrealEditor|UnrealBuildTool|ShaderCompileWorker|blender|^cl\\\$|dotnet|link|ffmpeg|RTS_Survival' } | Group-Object ProcessName | ForEach-Object { \\\$_.Name + ' x' + \\\$_.Count }"; }
mkdir -p $R/Content/ParisTerrainTmp; cp "$2" $COPY; md5sum $R/Content/RTS_Survival/Maps/COOP/Coop_Paris.umap $COPY
for n in 1 2; do
  for m in ${PARIS_ORDER:-Old New}; do
    [ \$m = $([ -n "$PARIS_BEFORE" ] && echo New || echo Old) ] && MAP=/Game/RTS_Survival/Maps/COOP/Coop_Paris || MAP=/Game/ParisTerrainTmp/TMP_Paris_perf
    who before_\$m\$n; bash $T/PerfAudit/run_gpu_probe.sh Paris\${m}_$1_\$n \$MAP $P
  done
done
who end
EOF
python $T/ParisMap/run_locked.py ${PARIS_KIND:-quiet} paris-terrain --wait 240 -- "$(cygpath -m "$(command -v bash)")" $W/quiet_job.sh > $W/quiet_raw.txt 2>&1
for m in Old_$1_1 New_$1_1 Old_$1_2 New_$1_2; do echo "== $m"; sed 's/.*RTS_PERF_PROBE //' $R/Saved/Logs/PerfProbe_Paris$m.log | grep "^step view" | cut -c1-120 | sort -u; echo "Default Material: $(grep -c 'Default Material will be used' $R/Saved/Logs/PerfProbe_Paris$m.log)"; done > $W/quiet_perf.txt
grep "exit=\|run_locked\|STOP\|umap\$" $W/quiet_raw.txt >> $W/quiet_perf.txt; cat $W/quiet_perf.txt

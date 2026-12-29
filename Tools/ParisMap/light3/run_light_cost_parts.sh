#!/bin/bash
# run_light_cost_parts.sh   Which part of B costs what: haze, light function and small lights switched off one by one, on today's map and on B.  Quiet PC, about 7 minutes.
export MSYS_NO_PATHCONV=1 BIN=DebugGame
R=D:/UE5Projects/RTS_Survival; A=$R/Source/Tools/ParisMap/light3; M=/Game/RTS_Survival/Maps/COOP; ON="ShowFlag.PostProcessMaterial 1&ShowFlag.LightFunctions 1&ShowFlag.PointLights 1"
if [ "$1" = part ]; then for m in Today:TMP_ParisLight Dusk:TMP_ParisDusk; do
  bash $R/Source/Tools/PerfAudit/run_gpu_probe.sh PLparts_${m%%:*} $M/${m#*:} "-PerfProbeViews=-13800,21624,4200,-58,-90;16300,3500,4700,-52,-90" -PerfProbeFov=90 \
   "-PerfProbeVariants=$ON|$ON&ShowFlag.PostProcessMaterial 0|$ON&ShowFlag.LightFunctions 0|$ON&ShowFlag.PointLights 0" -PerfProbeRepeats=5 -PerfProbeFrames=150 -PerfProbeWarmup=240 | grep "exit=\|RESULT"; done; exit 0; fi
rm -f $R/Saved/Logs/PerfProbe_PLparts_*.log
python $R/Source/Tools/ParisMap/run_locked.py quiet paris-atmosphere --debuggame --wait 600 -- "$(cygpath -m "$(command -v bash)")" $A/run_light_cost_parts.sh part
python - <<'P'
import re, statistics as st
for run in ("Today", "Dusk"):
    got = {}
    for q in open("D:/UE5Projects/RTS_Survival/Saved/Logs/PerfProbe_PLparts_%s.log" % run, errors="ignore"):
        m = re.search(r"step view=(\d+) variant=(\d+) repeat=(\d+) gpu_median=([\d.]+)", q)
        if m and int(m[3]): got.setdefault((int(m[1]), int(m[2])), []).append(float(m[4]))
    for v in (0, 1):
        base = st.median(got[v, 0]); print(run, ("street", "Arc")[v], "all %.2f ms" % base, "| haze and other post materials %.2f | light functions %.2f | small lights %.2f" % tuple(base - st.median(got[v, k]) for k in (1, 2, 3)))
P

#!/bin/bash
# run_berlin_fog.sh   Berlin's fires from the game camera without and with the fog of war, to compare with Paris.  Only reads Ger_Berlin.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; W=$R/Saved/Paris/atmo/berlin; mkdir -p $W
V=$(python - <<'PY'
import json
d = json.load(open("D:/UE5Projects/RTS_Survival/Saved/Berlin/terrain/Ger_Berlin_atmosphere.json"))
print(";".join("%.0f,%.0f,%.0f,-58,-90" % (f["x"], f["y"] + 2620, f["z"] + 4240) for f in d["fires"]))
PY
)
echo "BIN=DebugGame bash $R/Source/Tools/PerfAudit/run_gpu_probe.sh PAtmo_berlin /Game/RTS_Survival/Maps/GerMissions/Ger_Berlin '-PerfProbeViews=$V' '-PerfProbeVariants=ShowFlag.PostProcessMaterial 0|ShowFlag.PostProcessMaterial 1' -PerfProbeFov=90 -PerfProbeRepeats=1 -PerfProbeFrames=20 -PerfProbeWarmup=200" > $W/job.sh
python $R/Source/Tools/ParisMap/run_locked.py gpu paris-atmosphere --debuggame -- "$(cygpath -m "$(command -v bash)")" $W/job.sh > $W/raw.txt 2>&1
for i in 0 1 2 3 4; do mv -f $R/Saved/PerfAudit/Shots/PAtmo_berlin_view$i.png $W/fire$i.png; mv -f $R/Saved/PerfAudit/Shots/PAtmo_berlin_view${i}_var1.png $W/fire${i}_fog.png; done
grep -h "exit=\|RESULT\|run_locked" $W/raw.txt; ls $W

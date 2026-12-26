#!/bin/bash
# run_cost.sh <tag>   frame time and draw calls of the saved map in the running game at views 01, 11, 12 and 20 -> Saved/Warsaw/terrain/<tag>/cost.txt
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools; W=$R/Saved/Warsaw/terrain/$1; mkdir -p $W; touch $W/cost_start
V=$(python $T/WarsawMap/terrain/cost_views.py)
echo "BIN=DebugGame RES=1920x1080 bash $T/PerfAudit/run_gpu_probe.sh WAR_TER_cost /Game/RTS_Survival/Maps/GerMissions/Ger_Warschau '-PerfProbeViews=$V' '-PerfProbeVariants=ShowFlag.Niagara 1&ShowFlag.LightFunctions 1&csvprofile frames=300|ShowFlag.Niagara 0&ShowFlag.LightFunctions 1|ShowFlag.Niagara 1&ShowFlag.LightFunctions 0' -PerfProbeFov=90 -PerfProbeRepeats=3 -PerfProbeWarmup=60 -PerfProbeFrames=120" > $W/cost_job.sh
python $T/WarsawMap/run_locked.py quiet terrain --debuggame -- "$(cygpath -m "$(command -v bash)")" $W/cost_job.sh > $W/cost_raw.txt 2>&1
echo "exit $?"
python $T/WarsawMap/terrain/cost_views.py $1 | tee $W/cost.txt

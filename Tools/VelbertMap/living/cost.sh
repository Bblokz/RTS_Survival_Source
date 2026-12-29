#!/bin/bash
# cost.sh   What the living things cost on a copy of the saved Ger_Velbert (quiet slot through quiet_when_free.py, DebugGame; first argument: minutes to try): put in and taken out in turns at eight views. -> V:/RR_Velbert/living/test/cost.txt
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools; W=V:/RR_Velbert/living/test; G=$T/VelbertMap/living/cost_game.py
echo "BIN=DebugGame RES=1920x1080 bash $T/PerfAudit/run_gpu_probe.sh VEL_LIV_cost /Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Living_Scratch '-PerfProbeViews=$(python $T/VelbertMap/living/cost.py)' '-PerfProbeVariants=py $G 1|py $G 0' -PerfProbeFov=90 -PerfProbeRepeats=4 -PerfProbeWarmup=300 -PerfProbeFrames=120" > $W/cost_job.sh
python $T/VelbertMap/terrain/quiet_when_free.py ${1:-240} --debuggame -- "$(cygpath -m "$(command -v bash)")" $T/VelbertMap/living/oncopy.sh "$(cygpath -m "$(command -v bash)")" $W/cost_job.sh > $W/cost_raw.txt 2>&1
echo "exit $?"; python $T/VelbertMap/living/cost.py table | tee $W/cost.txt
grep "VELLIV COST" $R/Saved/Logs/PerfProbe_VEL_LIV_cost.log | cut -c1-200 | tail -4

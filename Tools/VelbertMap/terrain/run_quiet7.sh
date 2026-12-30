#!/bin/bash
# run_quiet7.sh <tag> <map package>   quiet lane, once, after round 8, on a fresh copy of the saved map (map package: .../Ger_Velbert/Scratch/Terrain_Scratch): the three lit lies, workshop, ravine and stump hill again, then the fight at lie 2 without a gap (60 frames per sample from the start of the script, 340 samples = about 3 to 4 minutes, past the second salvo), each sample with its seconds since the first Attack.
export MSYS_NO_PATHCONV=1 BIN=Development RES=1920x1080 VEL_COST_MODES=all VEL_COST_VIEWS=lie1,lie2,lie3,workshop,ravine1,stumps VEL_COST_LOG=quiet; T=D:/UE5Projects/RTS_Survival/Source/Tools; H=$T/VelbertMap/terrain; W=V:/RR_Velbert/terrain/$1; M=$2; F=V:/RR_Velbert/mission/scripts/fight_lie2.txt
if [ "$3" != inside ]; then exec python $H/quiet_when_free.py 240 -- "$(cygpath -m "$(command -v bash)")" $H/run_quiet7.sh "$1" "$2" inside; fi
C=/d/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions/Ger_Velbert; case "$M" in */Scratch/Terrain_Scratch) cp $C.umap $C/Scratch/Terrain_Scratch.umap || exit 1;; esac; mkdir -p $W
G=$T/PerfAudit/run_gpu_probe.sh; P="-PerfProbeFov=90"; L=D:/UE5Projects/RTS_Survival/Saved/Logs
bash $G VEL_TER_quiet $M "-PerfProbeViews=$(python $H/cost_views.py)" "-PerfProbeVariants=py $T/VelbertMap/heath/cost_rims.py all&py $H/req/cost_mode.py all" $P -PerfProbeFrames=120 -PerfProbeRepeats=2 -PerfProbeWarmup=150 > $W/quiet_raw.txt 2>&1
python $H/cost_views.py $1 | tee $W/cost_quiet.txt
bash $G VEL_TER_fight $M "-PerfProbeViews=$(VEL_COST_VIEWS=lie2 python $H/cost_views.py)" "-PerfProbeVariants=ShowFlag.Translucency 1" $P -PerfProbeFrames=60 -PerfProbeRepeats=340 -PerfProbeWarmup=5 "-VelbertScript=$(tr -d '\r\n' < $F)" >> $W/quiet_raw.txt 2>&1
python $H/fight_table.py $L/PerfProbe_VEL_TER_fight.log | tee -a $W/cost_quiet.txt

#!/bin/bash
# run_cost7.sh <tag> <map package> [picture names]   one job on the graphics card (a normal ticket): 1. GPU time of all views, the tour twice, a third time for views whose runs differ by more than 5 %; 2. the fight at lie 2
# (script words of the package Mission), sampled about every 13 s; 3. pictures (req/play_look.py). Result <tag>/cost.txt, pictures <tag>/play. Other editors may run beside it: then only the GPU times count.
export MSYS_NO_PATHCONV=1 VELBERT_TAG=$1; T=D:/UE5Projects/RTS_Survival/Source/Tools; H=$T/VelbertMap/terrain; W=V:/RR_Velbert/terrain/$1; mkdir -p $W; F=V:/RR_Velbert/mission/scripts/fight_lie2.txt; M=$2
export VEL_COST_MODES=all,noliving,dark,dark-noplants BIN=Development RES=1920x1080
if [ "$4" != inside ]; then exec python $T/VelbertMap/run_locked.py gpu vel-terrain -- "$(cygpath -m "$(command -v bash)")" $H/run_cost7.sh "$1" "$2" "$3" inside; fi
X=D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions; [ $X/Ger_Velbert/DA_Velbert_Layout.uasset -nt $X/Ger_Velbert.umap ] || echo "note: layout of the mission is the old one" | tee $W/note.txt
R=$T/VelbertMap/heath/cost_rims.py; C=$H/req/cost_mode.py; V="py $R all&py $C all|py $C noliving|py $C dark|py $R noplants"; P="-PerfProbeFov=90 -PerfProbeFrames=120"; L=D:/UE5Projects/RTS_Survival/Saved/Logs; G=$T/PerfAudit/run_gpu_probe.sh
if [ -z "$VEL_SKIP_COST" ]; then
bash $G VEL_TER_cost $M "-PerfProbeViews=$(VEL_COST_ROUNDS=2 python $H/cost_views.py)" "-PerfProbeVariants=$V" $P -PerfProbeRepeats=1 -PerfProbeWarmup=150 > $W/cost_raw.txt 2>&1
python $H/cost_views.py $1 | tee $W/cost.txt; grep -c "cost mode ERROR\|cost rims ERROR" $L/PerfProbe_VEL_TER_cost.log | sed 's/^/failed mode calls: /' | tee -a $W/cost.txt
A=$(python $H/cost_views.py $1 again); echo "views again: $A" | tee -a $W/cost.txt
[ -n "$A" ] && { export VEL_COST_VIEWS=$A; bash $G VEL_TER_again $M "-PerfProbeViews=$(python $H/cost_views.py)" "-PerfProbeVariants=$V" $P -PerfProbeRepeats=1 -PerfProbeWarmup=150 >> $W/cost_raw.txt 2>&1; VEL_COST_LOG=again python $H/cost_views.py $1 | tee -a $W/cost.txt; }
fi
[ -f $F ] && { bash $G VEL_TER_fight $M "-PerfProbeViews=$(VEL_COST_VIEWS=lie2 python $H/cost_views.py)" "-PerfProbeVariants=ShowFlag.Translucency 1" $P -PerfProbeRepeats=10 -PerfProbeWarmup=1200 "-VelbertScript=$(tr -d '\r\n' < $F)" >> $W/cost_raw.txt 2>&1; echo "fight at lie 2, one line per sample" | tee -a $W/cost.txt; grep "step view=\|script \[A\|salvo\|FAILED" $L/PerfProbe_VEL_TER_fight.log | cut -c1-220 | tail -40 | tee -a $W/cost.txt; }
echo "NUMBERS DONE $(date +%T)" | tee -a $W/cost.txt
[ -n "$3" ] && VELBERT_ONLY=$3 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject $M -game -windowed -ResX=1600 -ResY=900 -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate "-ExecCmds=scalability 3,py $H/req/play_look.py" -abslog=V:/RR_Velbert/terrain/logs/play_look.log > V:/RR_Velbert/terrain/logs/play_look.out 2>&1
echo "PICTURES DONE $(date +%T)" | tee -a $W/cost.txt

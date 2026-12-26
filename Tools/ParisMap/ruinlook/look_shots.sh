#!/bin/bash
# look_shots.sh <tag> [map package]   pictures of the running game at Epic, 1920 x 1080 -> Saved/Paris/ruins2/look/pics/<tag>/.  LOOK_VIEWS picks views, FRAMES=60 REPEATS=3 measures.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools; W=$R/Saved/Paris/ruins2/look; TAG=$1; MAP=${2:-/Game/RTS_Survival/Maps/COOP/Coop_Paris}
mkdir -p $W/pics/$TAG
python $T/ParisMap/ruinlook/look_views.py > $W/pics/$TAG/views.txt
echo "BIN=${BIN:-DebugGame} bash $T/PerfAudit/run_gpu_probe.sh RLook_$TAG $MAP '-PerfProbeViews=$(sed -n 1p $W/pics/$TAG/views.txt)' -PerfProbeFov=90 -PerfProbeRepeats=${REPEATS:-1} -PerfProbeFrames=${FRAMES:-8} -PerfProbeWarmup=${WARMUP:-200} '-PerfProbeVariants=ShowFlag.PostProcessMaterial 0' $EXTRA" > $W/pics/$TAG/job.sh
python $T/ParisMap/run_locked.py gpu ruins-look --debuggame -- "$(cygpath -m "$(command -v bash)")" $W/pics/$TAG/job.sh > $W/pics/$TAG/raw.txt 2>&1
i=0; for n in $(sed -n 2p $W/pics/$TAG/views.txt); do mv -f $R/Saved/PerfAudit/Shots/RLook_${TAG}_view$i.png $W/pics/$TAG/$n.png 2>/dev/null; i=$((i+1)); done
grep -E "exit=|View|view" $W/pics/$TAG/raw.txt | tail -40; ls $W/pics/$TAG/*.png | wc -l

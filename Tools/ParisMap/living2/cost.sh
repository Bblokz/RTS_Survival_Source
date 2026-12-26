#!/bin/bash
# cost.sh <map package>   this set shown (0), hidden (1), shown with the old birds (2), shown without the flocks (3), in turn, on the three views with the most of it. Through run_locked.py quiet.
export MSYS_NO_PATHCONV=1
[ -f D:/UE5Projects/RTS_Survival/Saved/Paris/living2/logs/not_ready ] && { echo 'STOP: the scene is not ready'; exit 8; }
R=D:/UE5Projects/RTS_Survival; S=$R/Source/Tools/ParisMap/living2
case "$1" in */TMP_Paris_scene) cp "$R/Content/RTS_Survival/Maps/COOP/Coop_Paris.umap" "$R/Content/${1#*/Game/}.umap" || exit 1;; esac      # always the map as it is now
. D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2/own_settings.sh cost; shared_state before
BIN=DebugGame EXEC="t.MaxFPS 0" bash $R/Source/Tools/PerfAudit/run_gpu_probe.sh L2_cost "/Game/${1#*/Game/}" "$GUS" -PerfProbeViews="$(python $S/cost.py views)" "-PerfProbeVariants=py $S/show.py 1|py $S/show.py 0|py $S/show.py 2|py $S/show.py 3" -PerfProbeRepeats=8 -PerfProbeWarmup=45 -PerfProbeFrames=120 > /dev/null
shared_state after; python $S/cost.py read

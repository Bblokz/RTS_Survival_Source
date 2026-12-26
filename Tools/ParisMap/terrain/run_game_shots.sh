#!/bin/bash
# run_game_shots.sh <tag>   the 17 fixed pictures from the running game (not the editor), 1920 x 1080, four looks of each view:
#   game/        Epic, no fog of war (standard for before/after tables)      game_fog/    Epic with the fog of war
#   game_low/    shadows, post process and textures on low (no fog)          game_lowlf/  the same, but light functions (cloud shade) on
# Berlin's opening view is taken in the same four looks as Berlin.png.  BERLIN_ONLY=1 / PARIS_ONLY=1 take one map.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools; W=$R/Saved/Paris/terrain/$1; S=$R/Saved/PerfAudit/Shots; mkdir -p $W/game $W/game_fog $W/game_low $W/game_lowlf
look() { echo -n "sg.ShadowQuality $1&sg.PostProcessQuality $1&sg.TextureQuality $1&r.LightFunctionQuality $2&ShowFlag.PostProcessMaterial $3"; }
V="$(look 3 1 0)|$(look 3 1 1)|$(look 0 0 0)|$(look 0 1 0)"
python $T/ParisMap/terrain/paris_views.py > $W/views.txt
{ [ -z "$BERLIN_ONLY" ] && echo "bash $T/PerfAudit/run_gpu_probe.sh PGame_$1 /Game/RTS_Survival/Maps/COOP/Coop_Paris '-PerfProbeViews=$(sed -n 1p $W/views.txt)' '-PerfProbeVariants=$V' -PerfProbeFov=90 -PerfProbeRepeats=1 -PerfProbeFrames=8 -PerfProbeWarmup=240"
  [ -z "$PARIS_ONLY" ] && echo "bash $T/PerfAudit/run_gpu_probe.sh BGame_$1 /Game/RTS_Survival/Maps/GerMissions/Ger_Berlin '-PerfProbeVariants=$V' -PerfProbeRepeats=1 -PerfProbeFrames=8 -PerfProbeWarmup=240"; } > $W/game_job.sh
python $T/ParisMap/run_locked.py gpu paris-terrain -- "$(cygpath -m "$(command -v bash)")" $W/game_job.sh > $W/game_raw.txt 2>&1
i=0; for n in $(sed -n 2p $W/views.txt); do
  for k in "0:game:" "1:game_fog:_var1" "2:game_low:_var2" "3:game_lowlf:_var3"; do IFS=: read -r _ d s <<< "$k"; mv -f $S/PGame_$1_view$i$s.png $W/$d/$n.png 2>/dev/null; done; i=$((i+1)); done
for k in "game:" "game_fog:_var1" "game_low:_var2" "game_lowlf:_var3"; do IFS=: read -r d s <<< "$k"; mv -f $S/BGame_$1_view0$s.png $W/$d/Berlin.png 2>/dev/null; done
grep "exit=" $W/game_raw.txt; ls $W/game | wc -l; echo "game pictures done"

#!/bin/bash
# run_light_cost.sh   GPU cost of design B against today's light on a QUIET PC, order today B B today, three game cameras.  About 12 minutes -> light_cost.py
# Two variants: shadow pages kept between frames (camera stands still) and drawn new in every frame (the worst case of a moving camera).
export MSYS_NO_PATHCONV=1 BIN=DebugGame
R=D:/UE5Projects/RTS_Survival; A=$R/Source/Tools/ParisMap/light3; M=/Game/RTS_Survival/Maps/COOP
if [ "$1" = part ]; then for m in 1:TMP_ParisLight 2:TMP_ParisDusk 3:TMP_ParisDusk 4:TMP_ParisLight; do
  bash $R/Source/Tools/PerfAudit/run_gpu_probe.sh PLight_${m%%:*} $M/${m#*:} "-PerfProbeViews=-13800,21624,4200,-58,-90;16300,3500,4700,-52,-90;-7000,-959,5200,-55,-90" -PerfProbeFov=90 \
   "-PerfProbeVariants=r.Shadow.Virtual.Cache 1|r.Shadow.Virtual.Cache 0" -PerfProbeRepeats=4 -PerfProbeFrames=150 -PerfProbeWarmup=240 | grep "exit=\|RESULT"; done; exit 0; fi
rm -f $R/Saved/Logs/PerfProbe_PLight_*.log
python $R/Source/Tools/ParisMap/run_locked.py quiet paris-atmosphere --debuggame --wait 600 -- "$(cygpath -m "$(command -v bash)")" $A/run_light_cost.sh part && python $A/light_cost.py

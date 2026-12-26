#!/bin/bash
# The living city in the running game on the private copy TMP_WarsawCity (dry_run.sh makes it) or on the real map (MAP=...). Through the lock tool:
#   python ../run_locked.py gpu   living-city --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" map_game.sh shots wide|kinds|"x,y;x,y"
#   python ../run_locked.py quiet living-city --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" map_game.sh cost
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; H=$R/Source/Tools/WarsawMap/livingcity; MAP=${MAP:-Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity/TMP_WarsawCity}
if [ "$1" = cost ]; then
  V=$(python $H/map_views.py views "5200,-17200;7300,-12600;-400,-28500;-10800,-2600")
  BIN=DebugGame EXEC="t.MaxFPS 0" bash $R/Source/Tools/PerfAudit/run_gpu_probe.sh WAR_LCT_cost "/$MAP" -PerfProbeViews="$V" "-PerfProbeVariants=py $H/show.py 1 1|py $H/show.py 1 0|py $H/show.py 0 0" -PerfProbeRepeats=9 -PerfProbeWarmup=60 -PerfProbeFrames=90 -PerfProbeFov=90 | tail -4
  python $H/map_views.py cost WAR_LCT_cost
else
  F="ShowFlag.PostProcessMaterial 0"      # no fog of war. The first of the three pictures only warms up
  BIN=DebugGame RES=1600x900 EXEC="t.MaxFPS 30" bash $R/Source/Tools/PerfAudit/run_gpu_probe.sh WAR_LCT_${3:-shots} "/$MAP" -PerfProbeViews="$(python $H/map_views.py views "$2")" "-PerfProbeVariants=$F|$F|$F" -PerfProbeFov=90 -PerfProbeRepeats=1 -PerfProbeWarmup=33 -PerfProbeFrames=27 | tail -3
  python $H/map_views.py sheet "$2" WAR_LCT_${3:-shots}
fi

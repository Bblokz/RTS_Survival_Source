#!/bin/bash
# game_shots.sh <run name> <map package> <12|kinds|"x,y;x,y">   two pictures 2 s apart per camera from the running game (scalability 3).
# 12 = the cameras of living2_count.py; kinds = one camera per kind in placed2.json, 30 m arm at -70 degrees (the default zoom).
# Run it through the lock tool:  python ../run_locked.py gpu paris-living2 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" game_shots.sh ...
R=D:/UE5Projects/RTS_Survival; NAME=$1; MAP=/Game/${2#*/Game/}      # Git Bash turns a leading /Game into C:/Program Files/Git/Game
VIEWS=$(python $R/Source/Tools/ParisMap/living2/shots.py views "$3")
export MSYS_NO_PATHCONV=1
F="ShowFlag.VisualizeTemporalUpscaler 0&ShowFlag.PostProcessMaterial 0"          # no fog of war: without own units nearly everything would be black. The first of the three pictures only warms up
[ -n "$LOW" ] && F="scalability 0&r.ScreenPercentage 50&sg.ShadowQuality 0&sg.PostProcessQuality 0&sg.TextureQuality 0&sg.EffectsQuality 0&$F"      # the lowest settings, half render size
. D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2/own_settings.sh $NAME ${LOW:+0}; shared_state before
if [ -z "$CHECKED" ]; then      # one camera first: a black picture ends the job here instead of using up the graphics turn
  BIN=DebugGame RES=800x450 EXEC="t.MaxFPS 30" bash $R/Source/Tools/PerfAudit/run_gpu_probe.sh "${NAME}_try" "$MAP" "$GUS" -PerfProbeViews="${VIEWS%%;*}" "-PerfProbeVariants=$F|$F" -PerfProbeFov=90 -PerfProbeRepeats=1 -PerfProbeWarmup=60 -PerfProbeFrames=8 > /dev/null
  python $R/Source/Tools/ParisMap/living2/shots.py bright "${NAME}_try" || exit 9
fi
BIN=DebugGame RES=1600x900 EXEC="t.MaxFPS 30" bash $R/Source/Tools/PerfAudit/run_gpu_probe.sh "$NAME" "$MAP" "$GUS" -PerfProbeViews="$VIEWS" "-PerfProbeVariants=$F|$F|$F|ShowFlag.PostProcessMaterial 1|ShowFlag.PostProcessMaterial 0&ShowFlag.VisualizeTemporalUpscaler 1" -PerfProbeFov=90 -PerfProbeRepeats=1 -PerfProbeWarmup=33 -PerfProbeFrames=27
python $R/Source/Tools/ParisMap/living2/shots.py sheet "$3" "$NAME"
shared_state after

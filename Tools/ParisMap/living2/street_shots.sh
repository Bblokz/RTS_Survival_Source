#!/bin/bash
# street_shots.sh   pictures of the lamps and cables that moved, on the real map (only read). Run it in one gpu slot. Views come from placed2.json.
# Two game starts, one per quality level: after the lowest settings the sun shadows do not come back in the same run, also not with "scalability 3".
export MSYS_NO_PATHCONV=1; R=D:/UE5Projects/RTS_Survival; P=$R/Saved/PerfAudit/Shots; O=$R/Saved/Paris/living2/shots/street; mkdir -p $O; rm -f $O/*.png
A="ShowFlag.VisualizeTemporalUpscaler 0&ShowFlag.PostProcessMaterial 0"
VIEWS=$(python $R/Source/Tools/ParisMap/living2/street_sheet.py views)
. $R/Source/Tools/ParisMap/living2/own_settings.sh street 3; shared_state before
for Q in normal lowest; do
  L=3; V="$A|$A"; [ $Q = lowest ] && { L=0; V="scalability 0&sg.ShadowQuality 0&sg.PostProcessQuality 0&sg.TextureQuality 0&sg.EffectsQuality 0&r.ScreenPercentage 50&$A|$A"; }
  . $R/Source/Tools/ParisMap/living2/own_settings.sh street $L; rm -f $P/street_view*.png
  BIN=DebugGame RES=1600x900 EXEC="t.MaxFPS 30" bash $R/Source/Tools/PerfAudit/run_gpu_probe.sh street /Game/RTS_Survival/Maps/COOP/Coop_Paris "$GUS" \
    "-PerfProbeViews=$VIEWS" "-PerfProbeVariants=$V" -PerfProbeFov=90 -PerfProbeRepeats=1 -PerfProbeWarmup=25 -PerfProbeFrames=8 | cut -c1-160
  for f in $P/street_view*_var1.png; do n=${f##*street_view}; cp "$f" $O/${Q}_${n%_var1.png}.png; done
done
shared_state after

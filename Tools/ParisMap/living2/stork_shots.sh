#!/bin/bash
# stork_shots.sh   pictures of req_stork.py's map, in one gpu slot: every view 11 times, about a second apart.
# 0-3 normal settings, 4 size panel | 5-7 lowest settings, 8 size panel | 9 fog of war on, lowest | 10 fog of war on, normal
export MSYS_NO_PATHCONV=1; R=D:/UE5Projects/RTS_Survival
A="ShowFlag.VisualizeTemporalUpscaler 0&ShowFlag.PostProcessMaterial 0"
L="scalability 0&sg.ShadowQuality 0&sg.PostProcessQuality 0&sg.TextureQuality 0&sg.EffectsQuality 0&r.ScreenPercentage 50&$A"
V="scalability 3&r.ScreenPercentage 100&$A|$A|$A|$A|ShowFlag.VisualizeTemporalUpscaler 1&ShowFlag.PostProcessMaterial 0|$L|$A|$A|ShowFlag.VisualizeTemporalUpscaler 1&ShowFlag.PostProcessMaterial 0|ShowFlag.VisualizeTemporalUpscaler 0&ShowFlag.PostProcessMaterial 1|scalability 3&r.ScreenPercentage 100&ShowFlag.VisualizeTemporalUpscaler 0&ShowFlag.PostProcessMaterial 1"
VIEWS=$(python -c "import json;print(';'.join(v for _,v in json.load(open('$R/Saved/Paris/living2/stork/views.json'))))")
. $R/Source/Tools/ParisMap/living2/own_settings.sh stork 3; shared_state before
BIN=DebugGame RES=1600x900 EXEC="t.MaxFPS 30" bash $R/Source/Tools/PerfAudit/run_gpu_probe.sh stork /Game/RTS_Survival/Blueprints/Environment/Paris/Living2/TMP_Paris_stork "$GUS" \
  "-PerfProbeViews=$VIEWS" "-PerfProbeVariants=$V" -PerfProbeFov=90 -PerfProbeRepeats=1 -PerfProbeWarmup=20 -PerfProbeFrames=8 | cut -c1-160
shared_state after

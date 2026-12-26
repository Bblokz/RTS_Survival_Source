#!/bin/bash
# birdtest.sh   which bird material stays whole at the lowest settings AND half render size? In a gpu slot, about 8 minutes.
# Two game starts with the same map and cameras: "high" starts from saved high settings and switches down, "low" starts from saved lowest settings, as a player would.
# View 0: eight test flocks (req_birdtest.py). Views 1-3: untouched real flocks (base 1, Champ de Mars at normal zoom, Kleber). The "size" variant shows the engine's own render size panel.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
[ -f $R/Saved/Paris/living2/logs/birdtest_ready ] || { echo "STOP: the test copy is not ready, slot given back"; exit 8; }
L="scalability 0&sg.ShadowQuality 0&sg.PostProcessQuality 0&sg.TextureQuality 0&sg.EffectsQuality 0&ShowFlag.PostProcessMaterial 0&r.ScreenPercentage 50"
V="$L|$L|$L|ShowFlag.VisualizeTemporalUpscaler 1|ShowFlag.VisualizeTemporalUpscaler 0&r.TSR.RejectionAntiAliasingQuality 2|r.TSR.RejectionAntiAliasingQuality 0&r.TSR.ShadingRejection.Flickering 1|r.TSR.ShadingRejection.Flickering 0&r.TSR.ShadingRejection.SampleCount 2&r.TSR.Velocity.WeightClampingSampleCount 4&r.TSR.Velocity.WeightClampingPixelSpeed 1|r.TSR.ShadingRejection.SampleCount 0&r.TSR.Velocity.WeightClampingSampleCount 0.001&r.TSR.Velocity.WeightClampingPixelSpeed 0.008&r.ScreenPercentage 75|r.ScreenPercentage 100|r.ScreenPercentage 50"
for START in low high; do
  [ $START = low ] && LEVEL=0 || LEVEL=3
  . $R/Source/Tools/ParisMap/living2/own_settings.sh birdtest_$START $LEVEL; shared_state "before $START"
  BIN=DebugGame RES=1600x900 EXEC="t.MaxFPS 30" bash $R/Source/Tools/PerfAudit/run_gpu_probe.sh birdtest_$START /Game/RTS_Survival/Blueprints/Environment/Paris/Living2/TMP_Paris_birdtest "$GUS" \
    "-PerfProbeViews=13000,25424,4199,-58,-90;-12800,30124,4199,-58,-90;-16200,-2970,2785,-70,-90;11000,-7875,4189,-58,-90" "-PerfProbeVariants=$V" -PerfProbeFov=90 -PerfProbeRepeats=1 -PerfProbeWarmup=33 -PerfProbeFrames=10 | grep -v "^summary" | cut -c1-120
  shared_state "after $START"
done

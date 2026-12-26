#!/bin/bash
# birdfix.sh   the pictures of the bird repair, in one gpu slot, about 8 minutes. View 0: lanes over base 2; 1: base 1; 2: Champ de Mars, usual zoom; 3: river near the Metro.
# Variants (the first picture has no _var): 0-2 full size, 3 panel | 4-6 87 %, 7 panel | 8-10 71 %, 11 panel | 12-14 50 % lowest, 15 panel | 16 fog of war on, lowest | 17 fog of war on, full size | 18 list of the materials in the log
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; [ -f $R/Saved/Paris/living2/logs/birdfix_ready ] || { echo "STOP: the test copy is not ready, slot given back"; exit 8; }
A="ShowFlag.VisualizeTemporalUpscaler 0&ShowFlag.PostProcessMaterial 0"; P="ShowFlag.VisualizeTemporalUpscaler 1"
F="scalability 3&r.ScreenPercentage 100&$A"; H="scalability 2&r.ScreenPercentage 87&$A"; M="scalability 1&r.ScreenPercentage 71&$A"
L="scalability 0&sg.ShadowQuality 0&sg.PostProcessQuality 0&sg.TextureQuality 0&sg.EffectsQuality 0&r.ScreenPercentage 50&$A"
V="$F|$A|$A|$P|$H|$A|$A|$P|$M|$A|$A|$P|$L|$A|$A|$P|ShowFlag.VisualizeTemporalUpscaler 0&ShowFlag.PostProcessMaterial 1|scalability 3&r.ScreenPercentage 100|$A&getall InstancedStaticMeshComponent OverrideMaterials"
. $R/Source/Tools/ParisMap/living2/own_settings.sh birdfix 3; shared_state before
BIN=DebugGame RES=1600x900 EXEC="t.MaxFPS 30" bash $R/Source/Tools/PerfAudit/run_gpu_probe.sh birdfix /Game/RTS_Survival/Blueprints/Environment/Paris/Living2/TMP_Paris_birdfix "$GUS" \
  "-PerfProbeViews=13000,25424,4199,-58,-90;-12800,30124,4199,-58,-90;-16200,-2970,2785,-70,-90;-600,15500,3600,-58,-90" "-PerfProbeVariants=$V" -PerfProbeFov=90 -PerfProbeRepeats=1 -PerfProbeWarmup=33 -PerfProbeFrames=10 | cut -c1-160
shared_state after

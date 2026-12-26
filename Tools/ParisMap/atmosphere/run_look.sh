#!/bin/bash
# run_look.sh <tag> [view names, * at the end allowed]   pictures from the running game on a private copy of Coop_Paris; Coop_Paris itself is only read.
#   ATMO_AREA=x0,x1,y0,y1  place a part only     KEEP=1 use the copy that is already there     FOG=1 also with the fog of war     LOW=1 also with effects, shadows, post process and textures at the lowest level
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/ParisMap; TAG=$1; W=$R/Saved/Paris/atmo/$TAG; L=$R/Saved/Paris/atmo/logs; S=$R/Saved/PerfAudit/Shots; shift; mkdir -p $W
COPY=$R/Content/RTS_Survival/Maps/COOP/TMP_ParisAtmo.umap
if [ -z "$KEEP" ]; then
  cp $R/Content/RTS_Survival/Maps/COOP/Coop_Paris.umap $COPY || exit 1
  python $T/run_locked.py ue paris-atmosphere -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $R/RTS_Survival.uproject \
    -run=pythonscript -script="$T/atmosphere/atmo_look_map.py" -unattended -nosplash -nullrhi -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L/look_map.log > $L/look_map.txt 2>&1
  echo "copy: exit $?"; grep -E "PARATMO|LogPython: Error|Fatal" $L/look_map.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-900
fi
P=$R/Saved/Paris/atmo/placed.json; [ -n "$ATMO_AREA" ] && P=$R/Saved/Paris/atmo/placed_area.json
python $T/atmosphere/atmo_views.py $P "$@" > $W/views.txt || exit 1
H="sg.EffectsQuality 3&sg.ShadowQuality 3&sg.PostProcessQuality 3&sg.TextureQuality 3"; X="sg.EffectsQuality 0&sg.ShadowQuality 0&sg.PostProcessQuality 0&sg.TextureQuality 0"
V="$H&ShowFlag.PostProcessMaterial 0"; K=""; [ -n "$LOW" ] && V="$V|$X&ShowFlag.PostProcessMaterial 0" && K="$K low"; [ -n "$FOG" ] && V="$V|$H&ShowFlag.PostProcessMaterial 1" && K="$K fog"
echo "BIN=DebugGame bash $R/Source/Tools/PerfAudit/run_gpu_probe.sh PAtmo_$TAG /Game/RTS_Survival/Maps/COOP/TMP_ParisAtmo '-PerfProbeViews=$(sed -n 1p $W/views.txt)' '-PerfProbeVariants=$V' -PerfProbeFov=90 -PerfProbeRepeats=1 -PerfProbeFrames=20 -PerfProbeWarmup=200" > $W/job.sh
python $T/run_locked.py gpu paris-atmosphere --debuggame -- "$(cygpath -m "$(command -v bash)")" $W/job.sh > $W/raw.txt 2>&1
i=0; for n in $(sed -n 2p $W/views.txt); do mv -f $S/PAtmo_${TAG}_view$i.png $W/$n.png 2>/dev/null; k=1; for q in $K; do mv -f $S/PAtmo_${TAG}_view${i}_var$k.png $W/${n}_$q.png 2>/dev/null; k=$((k+1)); done; i=$((i+1)); done
grep -h "RESULT\|exit=\|run_locked" $W/raw.txt; grep -hE "Default Material will be used|SpotOf_|LogNiagara: (Error|Warning)" $R/Saved/Logs/PerfProbe_PAtmo_$TAG.log | cut -c1-220 | sort | uniq -c | head; ls $W | tr '\n' ' '

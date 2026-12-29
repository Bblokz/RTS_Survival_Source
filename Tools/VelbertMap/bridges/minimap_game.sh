#!/bin/bash
# sh minimap_game.sh [jobs] : the map's own photo and the plate in the running game, in one graphics slot (Development). Needs the trial build of r7_trial.sh. jobs: before,plate,ui
set -u
export MSYS_NO_PATHCONV=1 MM_JOBS=${1:-before,plate,ui}
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/VelbertMap; L=V:/RR_Velbert/bridges/logs; S=$R/Content/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch
if [ "${2:-}" != inside ]; then python $T/run_locked.py gpu vel-bridges --wait 240 -- sh "$0" $MM_JOBS inside > $L/mm_game_lock.log 2>&1; echo "exit $?"; tail -n 60 $L/mm_game_lock.log; exit; fi
[ -e $S/Bridges_MiniMapPlate.umap ] || { echo "no map copy with the plate"; exit 1; }
U=$R/Saved/UISnapshot; K=V:/RR_Velbert/bridges/minimap/uisnapshot_before; mkdir -p $K $U; cp -p $U/*.png $U/*.exr $K/ 2>/dev/null          # the folder is shared: older pictures of others are put back below
for J in ${MM_JOBS//,/ }; do
  M=Bridges_MiniMapPlate; X=""; [ $J = before ] && { M=Bridges_MiniMap; cp $R/Content/RTS_Survival/Maps/GerMissions/Ger_Velbert.umap $S/$M.umap; }
  [ $J = ui ] && X="-UISnapshot -UISnapshotHeight=1080 -UISnapshotDelay=9 -UISnapshotOpenFullMap -UISnapshotCloseFullMapAtStep=1 -UISnapshotCombatPings"
  MM_JOB=$J timeout 420 D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe $R/RTS_Survival.uproject /Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/$M \
    -game -RenderOffscreen -windowed -ResX=1280 -ResY=720 -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate $X "-ExecCmds=scalability 3,py $T/bridges/mm_game.py" -abslog=$L/mm_game_$J.log > /dev/null 2>&1
  echo "$J exit $?"; grep -ahE "VELMM|UISNAPSHOT|Fatal error|LogPython: Error" $L/mm_game_$J.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-220 | tail -n 45
done
find $U -maxdepth 1 -type f -newer $K -exec cp -p {} V:/RR_Velbert/bridges/minimap/ui/ \; 2>/dev/null; cp -p $K/* $U/ 2>/dev/null; ls V:/RR_Velbert/bridges/minimap/ui | tail -20

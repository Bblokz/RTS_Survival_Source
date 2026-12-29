#!/bin/bash
# sh minimap_export.sh <tag> : the minimap's own ground picture (no fog of war, no widget) of an own copy of the map -> V:/RR_Velbert/bridges/minimap/<tag>.exr. BRG_DEV=1 = Development lane.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/VelbertMap; O=V:/RR_Velbert/bridges/minimap; N=Bridges_MiniMap; L=V:/RR_Velbert/bridges/logs/minimap_$1
X=$R/Content/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/$N.umap; P=$R/Saved/InfoTakeover/Minimap/$N
if [ "$2" != inside ]; then mkdir -p $O; python $T/run_locked.py gpu vel-bridges --wait 240 $([ -n "$BRG_DEV" ] || echo --debuggame) -- sh "$0" $1 inside > ${L}_lock.log 2>&1; echo "exit $?"; tail -4 ${L}_lock.log; ls -la $O; exit; fi
mkdir -p "$(dirname $X)"; rm -f $P.exr $P.png; cp ${BRG_MAP:-$R/Content/RTS_Survival/Maps/GerMissions/Ger_Velbert.umap} $X || exit 1
timeout 1200 D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$([ -n "$BRG_DEV" ] && echo UnrealEditor || echo UnrealEditor-Win64-DebugGame).exe $R/RTS_Survival.uproject /Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/$N \
  -game -RenderOffscreen -windowed -ResX=1280 -ResY=720 -unattended -nosplash -nosound -NoLiveCoding -MinimapTerrainExport -DisablePlugins=Fab,BpGeneratorUltimate "-ExecCmds=scalability 3" -abslog=$L.log
echo "game exit $?"; rm -f $X; grep -h "MINIMAP_EXPORT\|Fatal" $L.log | cut -c1-250; mv $P.exr $O/$1.exr

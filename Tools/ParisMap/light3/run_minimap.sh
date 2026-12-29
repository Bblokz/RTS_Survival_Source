#!/bin/bash
# run_minimap.sh   the minimap's own terrain picture in today's light (TMP_ParisLight) and in design B (TMP_ParisDusk): one graphics job, two short starts -> Saved/InfoTakeover/Minimap/TMP_Paris*.png
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; A=$R/Source/Tools/ParisMap/light3
if [ "$1" = part ]; then for m in TMP_ParisLight TMP_ParisDusk; do L=$R/Saved/Paris/light3/logs/minimap_$m.log
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $R/RTS_Survival.uproject /Game/RTS_Survival/Maps/COOP/$m -game -unattended -nosound -nosplash -NoLiveCoding -RenderOffscreen \
   -windowed -ResX=1280 -ResY=720 -DisablePlugins=Fab,BpGeneratorUltimate -MinimapTerrainExport -abslog=$L > /dev/null 2>&1; grep -h "MINIMAP_EXPORT\|Fatal" $L | cut -c1-250; done; exit 0; fi
python $R/Source/Tools/ParisMap/run_locked.py gpu paris-atmosphere --debuggame --wait 900 -- "$(cygpath -m "$(command -v bash)")" $A/run_minimap.sh part

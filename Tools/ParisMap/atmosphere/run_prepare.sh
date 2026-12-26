#!/bin/bash
# run_prepare.sh [build steps]   builds the assets and the map pair for run_turn.sh (with and without the effects), no graphics card.  Ends with Saved/Paris/atmo/turn/ready
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; A=$R/Source/Tools/ParisMap/atmosphere; W=$R/Saved/Paris/atmo/turn; mkdir -p $W; rm -f $W/ready
bash $A/run_cmdlet.sh $A/atmo_build.py build "only=${1:-systems} reset" | grep -E "^exit|RESULT|PARATMO|LogPython: Error|Trace"; grep -q "PARATMO DONE" $R/Saved/Paris/atmo/logs/build.log || exit 1
cp $R/Content/RTS_Survival/Maps/COOP/Coop_Paris.umap $R/Content/RTS_Survival/Maps/COOP/TMP_ParisAtmo.umap
ATMO_PAIR=1 python $R/Source/Tools/ParisMap/run_locked.py ue paris-atmosphere -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $R/RTS_Survival.uproject \
  -run=pythonscript -script="$A/atmo_look_map.py" -unattended -nosound -nosplash -nullrhi -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$R/Saved/Paris/atmo/logs/look_map.log > /dev/null 2>&1
grep -E "PARATMO (placed|copy|pair|the view)|LogPython: Error" $R/Saved/Paris/atmo/logs/look_map.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-700
grep -q "pair saved True 0" $R/Saved/Paris/atmo/logs/look_map.log && touch $W/ready && echo READY

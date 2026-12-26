#!/bin/bash
# run_new_look.sh   atmo_new_look.py in a rendering editor on TMP_ParisAtmoOpen (run_new_places.sh prepare).  Saves nothing.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/ParisMap; L=$R/Saved/Paris/atmo/logs/new_look.log
[ -f $R/Content/RTS_Survival/Maps/COOP/TMP_ParisAtmoOpen.umap ] || { echo "no copy: run_new_places.sh prepare first"; exit 1; }
python $T/run_locked.py gpu paris-atmosphere --debuggame --wait 900 -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" "-ExecCmds=py $T/atmosphere/atmo_new_look.py" \
  $LOOK_EXTRA -unattended -nosplash -NoLiveCoding -deterministicaudio -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 -abslog=$L > $R/Saved/Paris/atmo/logs/new_look.lock.txt 2>&1
echo "exit $?"; grep -E "PARATMO|LogPython: Error|Fatal|SpotOf_" $L | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-900

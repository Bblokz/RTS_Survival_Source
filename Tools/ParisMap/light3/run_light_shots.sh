#!/bin/bash
# run_light_shots.sh   light_shots.py in a rendering editor on TMP_ParisLight (a raw copy of Coop_Paris, made here).  Saves nothing in the project.
# LIGHT_KIND=ue + LIGHT_EXTRA=-nullrhi: try the script without the graphics card.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/ParisMap; O=$R/Saved/Paris/light3; L=$O/logs/light_shots.log
export LIGHT_PLAN LIGHT_COPY
KIND=${LIGHT_KIND:-gpu}
[ -f $R/Content/RTS_Survival/Maps/COOP/TMP_ParisLight.umap ] || cp $R/Content/RTS_Survival/Maps/COOP/Coop_Paris.umap $R/Content/RTS_Survival/Maps/COOP/TMP_ParisLight.umap || exit 1
python $T/run_locked.py $KIND paris-atmosphere --debuggame --wait 900 -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" "-ini:Game:[/Script/RTS_Survival.PurpleDeathGrowthSettings]:bWearsWetBodies=True" \
  "-ExecCmds=py $T/light3/light_shots.py" -PurpleDeathScript=$T/light3/pd_light.txt -PurpleDeathOut=$O/raw $LIGHT_EXTRA \
  -unattended -nosplash -NoLiveCoding -deterministicaudio -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 -abslog=$L > $O/logs/light_shots.lock.txt 2>&1
echo "exit $?"; grep -E "PARATMO|LogPython: Error|Fatal|PD_SCRIPT FAILED|TMP_M_Paris.*(rror|ailed)|error X" $L | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-900

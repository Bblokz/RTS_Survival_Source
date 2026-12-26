#!/bin/sh
# Copies Coop_Paris to a private package, runs living_place on the copy without saving, deletes the copy again.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
COPY=$R/Content/RTS_Survival/Blueprints/Environment/Paris/Living/TMP_ParisCopy.umap
LOG=$R/Saved/Paris/living/logs/dry_run.log
rm -f "$LOG"
cp $R/Content/RTS_Survival/Maps/COOP/Coop_Paris.umap "$COPY" || exit 1
python $R/Source/Tools/ParisMap/run_locked.py ue paris-living --debuggame -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" "-ExecCmds=py $R/Source/Tools/ParisMap/living/living_dry_run.py" \
  -unattended -nosplash -nullrhi -NoSound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit=$?"
rm -f "$COPY"
grep -E "PARLIV|LogPython: Error" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | grep -v "left out" | cut -c1-900

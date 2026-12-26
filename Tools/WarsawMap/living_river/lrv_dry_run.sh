#!/bin/sh
# Copies Ger_Warschau to a private package, runs lrv_place on the copy without saving, deletes the copy again.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
COPY=$R/Content/RTS_Survival/Blueprints/Environment/Warsaw/LivingRiver/TMP_WarsawCopy.umap
LOG=$R/Saved/Warsaw/living_river/logs/dry_run.log
MAP=$(ls $R/Content/RTS_Survival/Maps/GerMissions/Ger_Warschau/Ger_Warschau.umap $R/Content/RTS_Survival/Maps/GerMissions/Ger_Warschau.umap 2>/dev/null | head -1)
[ -n "$MAP" ] || { echo "no Ger_Warschau.umap yet"; exit 1; }
rm -f "$LOG"
cp "$MAP" "$COPY" || exit 1
python $R/Source/Tools/WarsawMap/run_locked.py ue living-river --debuggame -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" "-ExecCmds=py $R/Source/Tools/WarsawMap/living_river/lrv_dry_run.py" \
  -unattended -nosplash -nullrhi -NoSound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit=$?"
rm -f "$COPY"
grep -E "WARLRV|LogPython: Error" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-900

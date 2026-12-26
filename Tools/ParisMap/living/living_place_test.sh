#!/bin/sh
# Runs living_place_test.py in a throwaway editor without a graphics card, holding a Paris ue slot. Nothing is saved.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
LOG=$R/Saved/Paris/living/logs/place_test.log
rm -f "$LOG"
python $R/Source/Tools/ParisMap/run_locked.py ue paris-living --debuggame -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" "-ExecCmds=py $R/Source/Tools/ParisMap/living/living_place_test.py" \
  -unattended -nosplash -nullrhi -NoSound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit=$?"
grep -E "PARLIV|LogPython: Error" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | grep -v "left out" | cut -c1-500 | tail -150

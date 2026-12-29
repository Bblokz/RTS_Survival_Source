#!/bin/bash
# landmark_test.sh   landmark_test.py in a throwaway editor without the graphics card; nothing is saved. LM_SAVED=1: test the values on disk only.
export MSYS_NO_PATHCONV=1; R=D:/UE5Projects/RTS_Survival; L=$R/Saved/Paris/living2/logs/landmark_test${LM_SAVED:+_saved}.log
. $R/Source/Tools/ParisMap/living2/own_settings.sh landmark_test
python $R/Source/Tools/ParisMap/run_locked.py ue paris-living2 --debuggame -- D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" "-ExecCmds=py $R/Source/Tools/ParisMap/living2/landmark_test.py" "$GUS" \
  -unattended -nosplash -NoLiveCoding -nosound -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L > /dev/null 2>&1
echo "exit $?"; grep "LMTEST" $L | sed 's/.*LMTEST //' | cut -c1-600

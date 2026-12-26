#!/bin/sh
# living_sound_test.py: does every loop follow its mesh? Without a graphics card. Silent on the speakers.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
LOG=$R/Saved/Paris/living/logs/sound.log
rm -f "$LOG"
python $R/Source/Tools/ParisMap/run_locked.py ue paris-living --debuggame -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" "-ExecCmds=py $R/Source/Tools/ParisMap/living/living_sound_test.py" \
  -unattended -nosplash -nullrhi -deterministicaudio -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit=$?"
grep -E "PARLIV|LogPython: Error" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | grep -v "objects in the game" | cut -c1-3000

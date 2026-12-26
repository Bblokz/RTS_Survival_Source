#!/bin/bash
# run_death_dry.sh   atmo_death_test.py without the graphics card: sound settings in the running game, one house death, no pictures, no units.  Saves nothing.
export MSYS_NO_PATHCONV=1 ATMO_LOG=D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/logs/death_dry.log
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/ParisMap
python $T/run_locked.py ue paris-atmosphere --debuggame --wait 900 -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" "-ExecCmds=py $T/atmosphere/atmo_death_test.py" \
  -unattended -nosplash -nullrhi -NoLiveCoding -deterministicaudio -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$ATMO_LOG > $R/Saved/Paris/atmo/logs/death_dry.lock.txt 2>&1
echo "exit $?"; grep -aE "PARATMO DEATH|Fatal|Audio Hardware Device" $ATMO_LOG | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-420

#!/bin/sh
# Pictures of the shots on the real map, one throwaway editor in the graphics queue.   bash run_stills.sh [film ...]
export MSYS_NO_PATHCONV=1 WARSAW_FILMS="$*"
ROOT=D:/UE5Projects/RTS_Survival
LOG=$ROOT/Saved/Warsaw/cinema/logs/stills.log
rm -f "$LOG"
python $ROOT/Source/Tools/WarsawMap/run_locked.py gpu cinema --debuggame --wait 600 -- \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" $ROOT/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  "-ExecCmds=py $ROOT/Source/Tools/WarsawMap/cinema/stills.py" -unattended -nosplash -NoSound -NoLiveCoding \
  -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 -abslog=$LOG
echo "exit=$?"
grep "WarsawCinema" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | tail
python -X utf8 -B $ROOT/Source/Tools/WarsawMap/cinema/sheets.py

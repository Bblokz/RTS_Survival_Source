#!/bin/sh
# Pictures of the shots on the real map, one throwaway editor in the graphics queue.   bash run_stills.sh [film ...]
export MSYS_NO_PATHCONV=1 VELBERT_FILMS="$*"
ROOT=D:/UE5Projects/RTS_Survival
LOG=V:/RR_Velbert/cinema/logs/stills.log
rm -f "$LOG"
FLAG=--debuggame EXE=UnrealEditor-Win64-DebugGame.exe      # DEV=1: the Development editor (nothing is saved)
[ -n "$DEV" ] && FLAG= EXE=UnrealEditor.exe
python $ROOT/Source/Tools/VelbertMap/run_locked.py gpu vel-cinema $FLAG --wait 600 -- \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" $ROOT/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  "-ExecCmds=py $ROOT/Source/Tools/VelbertMap/cinema/stills.py" -unattended -nosplash -NoSound -NoLiveCoding \
  -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 -abslog=$LOG
echo "exit=$?"
grep "VelbertCinema" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | tail
python -X utf8 -B $ROOT/Source/Tools/VelbertMap/cinema/sheets.py

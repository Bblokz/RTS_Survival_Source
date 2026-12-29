#!/bin/bash
# look_pair.sh <tag> [views]   build (LOOK_BUILD=1: materials and test meshes) and before/after pictures, one job on the graphics card. Env passes through.
export MSYS_NO_PATHCONV=1 LOOK_TAG=$1 LOOK_VIEWS="$2"
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/ParisMap/ruinlook; W=$R/Saved/Paris/ruins2/look
[ -f $W/run.env ] && . $W/run.env      # what the next job should do can still change while it waits in the queue
[ -f $W/not_ready ] && { echo "sources are being changed: not started"; exit 7; }      # gives the card back at once
if [ "$LOOK_BUILD" = 1 ]; then
  sh $T/ruinlook_cmd.sh look_material_build.py mat_$1 || exit 1
  grep -q "RUINLOOK MATERIAL DONE" $W/logs/mat_$1.log || exit 1
  { [ -n "$NOMESH" ] && [ ! -f $W/force_mesh ]; } || { sh $T/ruinlook_cmd.sh look_meshes.py mesh_$1; grep -q "RUINLOOK MESHES" $W/logs/mesh_$1.log || exit 1; }
fi
. $R/Source/Tools/ParisMap/terrain/own_settings.sh ruinslook
D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe $R/RTS_Survival.uproject "-ExecCmds=py $T/${LOOK_SHOTS:-look_pair_shots.py}" "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  "$GUS" -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1920 -ResY=1080 -abslog=$W/logs/shots_$1.log > /dev/null 2>&1 &
P=$!; N=0
while kill -0 $P 2>/dev/null; do sleep 5; N=$((N+5)); [ $N -ge ${LIMIT:-2400} ] && { echo "timeout, ending own editor"; taskkill /F /PID $(cat /proc/$P/winpid); break; }; done
echo "editor ended after ${N}s"; grep -E "RUINLOOK|Traceback|Default Material will be used" $W/logs/shots_$1.log | head -20; ls $W/pics/$1 | wc -l

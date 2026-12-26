#!/bin/sh
# One turn on the graphics card for both picture tests: living_map_look.py on a private copy of Coop_Paris, then
# living_look_test.py (group 3, sound sync, frame time) on RTS_ToCopySmall. Neither saves anything.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
HERE=$R/Source/Tools/ParisMap/living
if [ "$1" != inside ]; then
  exec python $R/Source/Tools/ParisMap/run_locked.py gpu paris-living --debuggame -- "C:/Program Files/Git/bin/bash.exe" $HERE/living_gpu_batch.sh inside
fi
LOGS=$R/Saved/Paris/living/logs
COPY=$R/Content/RTS_Survival/Blueprints/Environment/Paris/Living/TMP_ParisCopy.umap
editor() {   # name, start map, script, seconds
  rm -f $LOGS/$1.log
  python -c "import subprocess,sys
p=subprocess.Popen(sys.argv[2:])
try: sys.exit(p.wait(float(sys.argv[1])))
except subprocess.TimeoutExpired:
    p.kill(); sys.exit(124)" $4 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" $R/RTS_Survival.uproject \
    "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=$2" "-ExecCmds=py $HERE/$3" -unattended -nosplash -NoLiveCoding -deterministicaudio \
    -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 -abslog=$LOGS/$1.log > /dev/null 2>&1
  echo "$1 exit=$?"
  grep -E "PARLIV|LogPython: Error" $LOGS/$1.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | grep -v "objects in the game\|left out" | cut -c1-2500 | tail -20
}
if [ "$LIV_SKIP" != map ]; then
  cp $R/Content/RTS_Survival/Maps/COOP/Coop_Paris.umap $COPY
  editor maplook /Engine/Maps/Templates/Template_Default living_map_look.py 540
  rm -f $COPY
fi
[ "$LIV_SKIP" = look ] || LIV_GROUPS=3 editor look /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall living_look_test.py 540
echo "batch finished"

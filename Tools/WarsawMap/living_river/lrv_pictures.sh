#!/bin/sh
# Pictures and frame time of this package in play on a private copy of the newest Ger_Warschau, in one job of at most 10 minutes.
# usage: lrv_pictures.sh gpu|ue      gpu: pictures. ue: rehearsal without a graphics card.  Development slot: the map needs the newest classes.
export MSYS_NO_PATHCONV=1 LRV_MAP_ONLY=1 LRV_LIMIT=540
R=D:/UE5Projects/RTS_Survival
LOG=$R/Saved/Warsaw/living_river/logs/pictures_$1.log
if [ "$1" = gpu ]; then EXTRA="-ResX=1600 -ResY=900"; else EXTRA=-nullrhi; export LRV_DRY=1; fi
rm -f "$LOG"
python $R/Source/Tools/WarsawMap/run_locked.py $1 living-river -- python -c "import subprocess,sys
p=subprocess.Popen(sys.argv[2:])
try: sys.exit(p.wait(float(sys.argv[1])))
except subprocess.TimeoutExpired:
    p.kill(); sys.exit(124)" 600 \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe" $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  "-ExecCmds=py $R/Source/Tools/WarsawMap/living_river/lrv_look_test.py" -unattended -nosplash -NoLiveCoding -deterministicaudio $EXTRA \
  -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit=$?"
rm -f $R/Content/RTS_Survival/Blueprints/Environment/Warsaw/LivingRiver/TMP_WarsawLook.umap
grep -E "WARLRV|LogPython: Error|Failed to compile Material" "$LOG" | sed 's/^\[[0-9.]*-\([0-9.]*\):[0-9]*\]\[[^]]*\]/\1 /' | cut -c1-1200 | tail -60
if [ "$1" = gpu ]; then python $R/Source/Tools/WarsawMap/living_river/lrv_map_sheet.py | cut -c1-900; fi

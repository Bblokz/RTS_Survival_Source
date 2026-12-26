#!/bin/sh
# run_test.sh <fight|map|pictures> [dev]   throwaway editor with poles_test.py through the lock tool; log and result in Saved/Warsaw/poles/<mode>
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_Survival; BIN=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64
export POLES_MODE=$1; OUT=$ROOT/Saved/Warsaw/poles/$1; mkdir -p $OUT; rm -f $OUT/result.json $OUT/run.log
EXE=$BIN/UnrealEditor-Win64-DebugGame.exe; CFG=--debuggame; [ "$2" = "dev" ] && EXE=$BIN/UnrealEditor.exe && CFG=
SLOT=ue; GFX=-nullrhi; LIMIT="C:/PROGRA~1/Git/usr/bin/timeout.exe 1200"; [ "$1" = "pictures" ] && LIMIT="C:/PROGRA~1/Git/usr/bin/timeout.exe 480"   # a hard end, whatever happens
[ "$1" = "pictures" ] && SLOT=gpu && GFX="-ResX=1600 -ResY=900 -windowed"
python $ROOT/Source/Tools/WarsawMap/run_locked.py $SLOT poles $CFG --wait 600 -- $LIMIT "$EXE" $ROOT/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" \
  -ExecCmds="py $ROOT/Source/Tools/WarsawMap/poles/poles_test.py" $GFX -NoSound -unattended -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$OUT/run.log > $OUT/slot.txt 2>&1
echo "exit=$?"; rm -f $ROOT/Content/RTS_Survival/Blueprints/Squads/Pol/TMP_WarsawPoles_$1.umap; grep -a "POLES" $OUT/run.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-400 | tail -40

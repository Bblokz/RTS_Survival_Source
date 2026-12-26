#!/bin/bash
# test.sh <log> [NAME=value ...]   throwaway editor on RTS_ToCopySmall, never saved, quits itself. POC_PICS=1: pictures on a private copy of Ger_Warschau with the graphics card, else the logic test with NullRHI
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; LOG=$R/Saved/Warsaw/pockets/logs/$1.log; shift
for kv in "$@"; do export "$kv"; done
KIND=ue; MODE=-nullrhi; [ "$POC_PICS" = 1 ] && KIND=gpu && MODE="-windowed -ResX=1600 -ResY=900"
[ -n "$POC_DRY" ] && KIND=ue && MODE=-nullrhi      # POC_PICS=1 POC_DRY=1: the whole picture run without taking pictures
# pictures run in the Development editor: DebugGame would block the C++ builds of the other session
[ "$POC_PICS" = 1 ] && EXE=${EXE:-UnrealEditor.exe}
python $R/Source/Tools/WarsawMap/run_locked.py $KIND pockets --wait ${WAIT:-600} -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/${EXE:-UnrealEditor-Win64-DebugGame.exe}" $R/RTS_Survival.uproject \
 "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" -ExecCmds="py $R/Source/Tools/WarsawMap/pockets/pockets_test.py" \
 $MODE -unattended -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -deterministicaudio -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
rm -f "$R/Content/RTS_Survival/Blueprints/Environment/Warsaw/Pockets/TMP_WarsawPockets.umap"      # the private map copy of the pictures
grep -E "POCTEST|Fatal error|Unhandled" $LOG | sed 's/.*POCTEST //' | cut -c1-330

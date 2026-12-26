#!/bin/sh
# ships_test.sh [gpu]   ships_test.py in a throwaway editor: without graphics (default) or with pictures
export MSYS_NO_PATHCONV=1 PYTHONDONTWRITEBYTECODE=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/WarsawMap; K=ue; X=-nullrhi; [ "$1" = gpu ] && { K=gpu; X=-RenderOffscreen; }
python $T/run_locked.py $K river --wait 240 --debuggame -- python $T/landmarks/gated_editor.py D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" "-ExecCmds=py $T/river/ships_test.py" $X -unattended -nosplash -nosound -NoLiveCoding \
  -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$R/Saved/Warsaw/river/ships_$K.log > /dev/null 2>&1
echo "exit $?"; grep -aE "RIVER|Traceback|Fatal error|WallHole.*(rror|arning)" $R/Saved/Warsaw/river/ships_$K.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-330

#!/bin/sh
# landmarks_test.sh [logic]: landmarks_pie_test.py in a throwaway editor; with pictures behind the graphics card lock,
# or logic only (-nullrhi, a plain Unreal slot)
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
T=$R/Source/Tools/WarsawMap
KIND=gpu; EXTRA=-RenderOffscreen; LOG=pie_test
[ "$1" = logic ] && { KIND=ue; EXTRA="-nullrhi -LmkNoPics"; LOG=pie_logic; }
mkdir -p $R/Saved/Warsaw/landmarks/test
/e/Python11/python.exe $T/run_locked.py $KIND landmarks --wait 300 --debuggame -- E:/Python11/python.exe $T/landmarks/gated_editor.py "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" $R/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" "-ExecCmds=py $T/landmarks/landmarks_pie_test.py" $EXTRA -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$R/Saved/Warsaw/landmarks/$LOG.log > /dev/null 2>&1
echo "exit $?"
grep -a "WLMT" $R/Saved/Warsaw/landmarks/$LOG.log | sed 's/.*WLMT //'
grep -aE "ABellTower|WallHole.*(rror|arning)" $R/Saved/Warsaw/landmarks/$LOG.log | sort | uniq -c | head

#!/bin/sh
# vault_test.sh logic|pics|map : vault_test.py in a throwaway Development editor (it has the vault classes) on RTS_ToCopySmall, never saved
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
KIND=ue; EXTRA="-nullrhi -VaultLogic"; LOG=test_logic
[ "$1" = pics ] && { KIND=gpu; EXTRA="-RenderOffscreen -ResX=1600 -ResY=900"; LOG=test_pics; }
[ "$1" = map ] && { KIND=gpu; EXTRA="-RenderOffscreen -ResX=1600 -ResY=900 -VaultMap"; LOG=test_map; }
COPY=$R/Content/RTS_Survival/Maps/UnitTests/WAR_VLT_PicCopy.umap      # my own throwaway copy of the map
mkdir -p $R/Saved/Warsaw/vault/pictures
E:/Python11/python.exe $R/Source/Tools/WarsawMap/run_locked.py $KIND vault --wait 240 -- E:/Python11/python.exe $R/Source/Tools/ParisMap/landmarks/gated_editor.py "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe" $R/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" "-ExecCmds=py $R/Source/Tools/WarsawMap/vault/vault_test.py" $EXTRA -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$R/Saved/Warsaw/vault/$LOG.log > /dev/null 2>&1
echo "exit $?"
rm -f "$COPY"
grep -a "VLTT" $R/Saved/Warsaw/vault/$LOG.log | sed 's/.*VLTT //'

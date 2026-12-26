#!/bin/sh
# Throwaway test editor on RTS_ToCopySmall (nothing is saved). sh editor.sh ue|gpu   (run in the background; quit it with paris_cmd)
export MSYS_NO_PATHCONV=1 PARIS_CHANNEL=paris-tower-$1
ROOT=D:/UE5Projects/RTS_Survival
CMD=$ROOT/Saved/Paris/cmd/paris-tower-$1
mkdir -p $CMD $ROOT/Saved/Paris/tower/logs
rm -f $CMD/server_ready.txt $CMD/req_* $CMD/res_* $CMD/tmp_*
RHI=-nullrhi; [ "$1" = gpu ] && RHI="-RenderOffscreen -dpcvars=r.Streaming.PoolSize=1500"
python $ROOT/Source/Tools/ParisMap/run_locked.py $1 paris-tower --wait 180 -- D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe $ROOT/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" "-ExecCmds=py $ROOT/Source/Tools/ParisMap/paris_editor_server.py" $RHI -unattended -nosplash -NoSound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$ROOT/Saved/Paris/tower/logs/editor_$1.log

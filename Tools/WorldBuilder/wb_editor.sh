#!/bin/sh
# Throwaway editor on the world builder worktree, driven by wb_cmd.py. WB_RHI=-RenderOffscreen for pictures (check
# nvidia-smi first), default -nullrhi. WB_EDITOR=-Win64-DebugGame runs the DebugGame editor. Quit: python wb_cmd.py -c "unreal.SystemLibrary.quit_editor()"
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_WorldBuilder
CMD=$ROOT/Saved/WorldBuilder/cmd
mkdir -p $CMD $ROOT/Saved/WorldBuilder/logs
rm -f $CMD/server_ready.txt $CMD/req_* $CMD/res_* $CMD/tmp_*
LOG=$ROOT/Saved/WorldBuilder/logs/editor_$(date +%m%d_%H%M).log
MAP=${WB_MAP:-/Engine/Maps/Entry}
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor${WB_EDITOR}.exe" $ROOT/RTS_SurvivalWorldBuilder.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=$MAP" -ExecCmds="py $ROOT/Source/Tools/WorldBuilder/wb_editor_server.py" ${WB_RHI:--nullrhi} -unattended -nosplash -NoSound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog=$LOG > /dev/null 2>&1 &
echo "started pid $! log $LOG"
WAITED=0
while [ ! -f $CMD/server_ready.txt ]; do
  sleep 5; WAITED=$((WAITED+5))
  if [ $WAITED -ge 900 ]; then echo "server not ready after 900 s"; exit 1; fi
done
echo "ready after ${WAITED}s, editor pid $(cat $CMD/server_ready.txt)"

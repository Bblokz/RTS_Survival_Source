#!/bin/sh
# Throwaway Field_DesertFelsentor editor for round 6+ (dfs_editor_server.py, command folder Saved/FieldMaps/cmd_dfs).
# Default -nullrhi (no GPU: other editors may share the 12 GB card, memory gpu-oom-crashes-other-editors).
# Pass "gpu" as $1 for a rendering editor (scene captures) - only after nvidia-smi shows > 4 GB free.
# Never saves by itself. Quit: python dfs_cmd.py -c "unreal.SystemLibrary.quit_editor()"
export MSYS_NO_PATHCONV=1
MAP=/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_DesertFelsentor
CMD=D:/UE5Projects/RTS_Survival/Saved/FieldMaps/cmd_dfs
mkdir -p $CMD D:/UE5Projects/RTS_Survival/Saved/FieldMaps/DesertFelsentor/logs
rm -f $CMD/server_ready.txt $CMD/req_* $CMD/res_* $CMD/tmp_*
LOG=D:/UE5Projects/RTS_Survival/Saved/FieldMaps/DesertFelsentor/logs/editor_$(date +%m%d_%H%M).log
RHI=-nullrhi
if [ "$1" = "gpu" ]; then RHI="-RenderOffscreen -dpcvars=r.Streaming.PoolSize=1500"; fi
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=$MAP" -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/FieldMaps/dfs_editor_server.py" $RHI -unattended -nosplash -NoSound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog=$LOG > /dev/null 2>&1 &
echo "started pid $! log $LOG"
WAITED=0
while [ ! -f $CMD/server_ready.txt ]; do
  sleep 5; WAITED=$((WAITED+5))
  if [ $WAITED -ge 900 ]; then echo "server not ready after 900 s"; exit 1; fi
done
echo "ready after ${WAITED}s, editor pid $(cat $CMD/server_ready.txt)"

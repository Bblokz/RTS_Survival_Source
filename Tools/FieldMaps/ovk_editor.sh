#!/bin/sh
# Throwaway Field_OreViadukt editor (field_editor_server.py, command folder Saved/FieldMaps/cmd) WITH the GPU, for the
# round-4 expansion pass and its shots. Default -nullrhi (other editors share the 12 GB card); pass "gpu" for scene
# captures, only after nvidia-smi shows > 4 GB free. Never saves by itself.
# Quit: python field_cmd.py -c "unreal.SystemLibrary.quit_editor()"
export MSYS_NO_PATHCONV=1
MAP=/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_OreViadukt
CMD=D:/UE5Projects/RTS_Survival/Saved/FieldMaps/cmd
mkdir -p $CMD D:/UE5Projects/RTS_Survival/Saved/FieldMaps/OreViadukt/logs
rm -f $CMD/server_ready.txt $CMD/req_* $CMD/res_* $CMD/tmp_*
LOG=D:/UE5Projects/RTS_Survival/Saved/FieldMaps/OreViadukt/logs/editor_$(date +%m%d_%H%M).log
RHI=-nullrhi
if [ "$1" = "gpu" ]; then RHI="-RenderOffscreen -dpcvars=r.Streaming.PoolSize=1500"; fi
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=$MAP" -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/FieldMaps/field_editor_server.py" $RHI -unattended -nosplash -NoSound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog=$LOG > /dev/null 2>&1 &
echo "started pid $! log $LOG"
WAITED=0
while [ ! -f $CMD/server_ready.txt ]; do
  sleep 5; WAITED=$((WAITED+5))
  if [ $WAITED -ge 900 ]; then echo "server not ready after 900 s"; exit 1; fi
done
echo "ready after ${WAITED}s, editor pid $(cat $CMD/server_ready.txt)"

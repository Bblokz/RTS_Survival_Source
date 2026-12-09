#!/bin/sh
# Throwaway Field_BerlinKanal editor for round 6+ (bku_editor_server.py, command folder Saved/FieldMaps/cmd_bku),
# -nullrhi: no GPU use, because the shared 12 GB card is nearly full while the owner's editor is open
# (memory gpu-oom-crashes-other-editors). Never saves by itself. Quit: python bku_cmd.py -c "unreal.SystemLibrary.quit_editor()"
export MSYS_NO_PATHCONV=1
MAP=/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_BerlinKanal
CMD=D:/UE5Projects/RTS_Survival/Saved/FieldMaps/cmd_bku
mkdir -p $CMD D:/UE5Projects/RTS_Survival/Saved/FieldMaps/BerlinKanal/logs
rm -f $CMD/server_ready.txt $CMD/req_* $CMD/res_* $CMD/tmp_*
LOG=D:/UE5Projects/RTS_Survival/Saved/FieldMaps/BerlinKanal/logs/editor_$(date +%m%d_%H%M).log
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=$MAP" -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/FieldMaps/bku_editor_server.py" -RenderOffscreen -unattended -nosplash -NoSound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding $BKU_EXTRA_ARGS -abslog=$LOG > /dev/null 2>&1 &
echo "started pid $! log $LOG"
WAITED=0
while [ ! -f $CMD/server_ready.txt ]; do
  sleep 5; WAITED=$((WAITED+5))
  if [ $WAITED -ge 900 ]; then echo "server not ready after 900 s"; exit 1; fi
done
echo "ready after ${WAITED}s, editor pid $(cat $CMD/server_ready.txt)"

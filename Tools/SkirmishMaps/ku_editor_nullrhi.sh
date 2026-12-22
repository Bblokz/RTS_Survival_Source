#!/bin/sh
# Throwaway SK_Kursk editor for QA and tests (ku_editor_server.py, command folder Saved/SkirmishMaps/cmd_ku),
# -nullrhi: no GPU use, because the shared 12 GB card is nearly full while the owner's editor is open
# (memory gpu-oom-crashes-other-editors). Never saves by itself. Quit: python ku_cmd.py -c "unreal.SystemLibrary.quit_editor()"
export MSYS_NO_PATHCONV=1
MAP=${KU_MAP:-/Game/RTS_Survival/Maps/Skirmish/SK_Kursk}
CMD=${KU_CMD_DIR:-D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/cmd_ku}
export KU_CMD_DIR=$CMD
mkdir -p $CMD D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Kursk/logs
rm -f $CMD/server_ready.txt $CMD/req_* $CMD/res_* $CMD/tmp_*
LOG=D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Kursk/logs/editor_$(date +%m%d_%H%M).log
"${KU_EDITOR_EXE:-D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe}" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=$MAP" -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/ku_editor_server.py" -nullrhi -unattended -nosplash -NoSound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding $KU_EXTRA_ARGS -abslog=$LOG > /dev/null 2>&1 &
echo "started pid $! log $LOG"
WAITED=0
while [ ! -f $CMD/server_ready.txt ]; do
  sleep 5; WAITED=$((WAITED+5))
  if [ $WAITED -ge 900 ]; then echo "server not ready after 900 s"; exit 1; fi
done
echo "ready after ${WAITED}s, editor pid $(cat $CMD/server_ready.txt)"

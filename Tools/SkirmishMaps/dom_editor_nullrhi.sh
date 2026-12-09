#!/bin/sh
# Throwaway SK_Domruine editor for QA and tests (dom_editor_server.py, command folder Saved/SkirmishMaps/cmd_dom),
# -nullrhi: no GPU use, because the shared 12 GB card is nearly full while the owner's editor is open
# (memory gpu-oom-crashes-other-editors). Never saves by itself. Quit: python dom_cmd.py -c "unreal.SystemLibrary.quit_editor()"
export MSYS_NO_PATHCONV=1
MAP=/Game/RTS_Survival/Maps/Skirmish/SK_Domruine
CMD=D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/cmd_dom
mkdir -p $CMD D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/logs
rm -f $CMD/server_ready.txt $CMD/req_* $CMD/res_* $CMD/tmp_*
LOG=D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/logs/editor_$(date +%m%d_%H%M).log
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=$MAP" -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/dom_editor_server.py" -nullrhi -unattended -nosplash -NoSound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding $DOM_EXTRA_ARGS -abslog=$LOG > /dev/null 2>&1 &
echo "started pid $! log $LOG"
WAITED=0
while [ ! -f $CMD/server_ready.txt ]; do
  sleep 5; WAITED=$((WAITED+5))
  if [ $WAITED -ge 900 ]; then echo "server not ready after 900 s"; exit 1; fi
done
echo "ready after ${WAITED}s, editor pid $(cat $CMD/server_ready.txt)"

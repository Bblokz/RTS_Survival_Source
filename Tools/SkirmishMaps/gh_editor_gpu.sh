#!/bin/sh
# Throwaway SK_Greenhouse GPU editor for screenshots (gh_editor_server.py, command folder Saved/SkirmishMaps/cmd_gh),
# -RenderOffscreen: real renderer without a window. Check nvidia-smi first (shared 12 GB card); never run it next to
# the -nullrhi build editor (same command folder). Never saves by itself. GH_EDITOR_EXE: another binary (save SK_Greenhouse
# only from UnrealEditor-Win64-DebugGame.exe: a Development binary that lacks the Greenhouse ambience type drops it). Quit: python gh_cmd.py -c "unreal.SystemLibrary.quit_editor()"
export MSYS_NO_PATHCONV=1
MAP=${GH_MAP:-/Game/RTS_Survival/Maps/Skirmish/SK_Greenhouse}      # GH_MAP: another map (gh_lookdev.py wants a template)
CMD=${GH_CMD_DIR:-D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/cmd_gh}
export GH_CMD_DIR=$CMD
mkdir -p $CMD D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/logs
rm -f $CMD/server_ready.txt $CMD/req_* $CMD/res_* $CMD/tmp_*
LOG=D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/logs/editor_$(date +%m%d_%H%M).log
"${GH_EDITOR_EXE:-D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe}" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=$MAP" -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/gh_editor_server.py" -RenderOffscreen -unattended -nosplash -NoSound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding $GH_EXTRA_ARGS -abslog=$LOG > /dev/null 2>&1 &
echo "started pid $! log $LOG"
WAITED=0
while [ ! -f $CMD/server_ready.txt ]; do
  sleep 5; WAITED=$((WAITED+5))
  if [ $WAITED -ge 900 ]; then echo "server not ready after 900 s"; exit 1; fi
done
echo "ready after ${WAITED}s, editor pid $(cat $CMD/server_ready.txt)"

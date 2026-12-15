#!/bin/sh
# Throwaway SK_Wrack GPU editor for screenshots (wr_editor_server.py, command folder Saved/SkirmishMaps/cmd_wr),
# -RenderOffscreen: real renderer without a window. Check nvidia-smi first (shared 12 GB card); never run it next to
# the -nullrhi build editor (same command folder). Never saves by itself. WR_EDITOR_EXE: another binary (save SK_Wrack
# only from UnrealEditor-Win64-DebugGame.exe: a Development binary that lacks the Greenhouse ambience type drops it). Quit: python wr_cmd.py -c "unreal.SystemLibrary.quit_editor()"
export MSYS_NO_PATHCONV=1
MAP=${WR_MAP:-/Game/RTS_Survival/Maps/Skirmish/SK_Wrack}      # WR_MAP: another map (another map)
CMD=${WR_CMD_DIR:-D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/cmd_wr}
export WR_CMD_DIR=$CMD
mkdir -p $CMD D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Wrack/logs
rm -f $CMD/server_ready.txt $CMD/req_* $CMD/res_* $CMD/tmp_*
LOG=D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Wrack/logs/editor_$(date +%m%d_%H%M).log
"${WR_EDITOR_EXE:-D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe}" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=$MAP" -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/wr_editor_server.py" -RenderOffscreen -unattended -nosplash -NoSound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding $WR_EXTRA_ARGS -abslog=$LOG > /dev/null 2>&1 &
echo "started pid $! log $LOG"
WAITED=0
while [ ! -f $CMD/server_ready.txt ]; do
  sleep 5; WAITED=$((WAITED+5))
  if [ $WAITED -ge 900 ]; then echo "server not ready after 900 s"; exit 1; fi
done
echo "ready after ${WAITED}s, editor pid $(cat $CMD/server_ready.txt)"

#!/bin/bash
# esc_shots.sh: esc_shots.py in a throwaway Development editor behind the graphics card lock, one job of at most 8 minutes. The map is loaded, never saved.
export MSYS_NO_PATHCONV=1 WARSAW_CHANNEL=escarpment-pics WARSAW_NOSAVE=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/WarsawMap; C=$R/Saved/Warsaw/cmd/escarpment-pics; O=$R/Saved/Warsaw/escarpment
mkdir -p "$C" $O/pics2; rm -f "$C"/req_*.py "$C"/res_*.txt "$C/server_ready.txt"
TAKE="run_locked.py gpu escarpment --wait 240"; [ -n "$ESC_SWAP" ] && TAKE="swap_place.py $ESC_SWAP escarpment"      # ESC_SWAP=<text in the giver's command>, only when the orchestrator agreed it
python $T/$TAKE -- D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe \
  $R/RTS_Survival.uproject "-ExecCmds=py $T/warsaw_editor_server.py" "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  -unattended -nosplash -nosound -RenderOffscreen -ResX=1600 -ResY=900 -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$O/shots.log > $O/shots_lock.log 2>&1 &
LOCK=$!
while [ ! -f "$C/server_ready.txt" ]; do kill -0 $LOCK 2>/dev/null || { echo "editor ended early"; tail -4 $O/shots_lock.log; exit 1; }; sleep 3; done
python $T/warsaw_cmd.py ${1:-$T/escarpment/esc_shots.py} --timeout 430
python $T/warsaw_cmd.py -c "unreal.SystemLibrary.quit_editor()" --timeout 60 > /dev/null
wait $LOCK; echo "editor closed, exit $?"; ls $O/pics2

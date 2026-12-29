#!/bin/bash
# bash pics_road.sh (BRG_DEV=1: Development) : brg_shots_road.py in a throwaway DebugGame editor with graphics, on an own copy of the map that is made inside the slot and deleted after it.
export MSYS_NO_PATHCONV=1 VELBERT_CHANNEL=bridges-road VELBERT_NOSAVE=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/VelbertMap; C=V:/RR_Velbert/cmd/bridges-road; L=V:/RR_Velbert/bridges/logs
export VELBERT_BOOT=$T/bridges/brg_shots_road.py
X=$R/Content/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Bridges_Scratch.umap
if [ "$1" != inside ]; then
  mkdir -p $C V:/RR_Velbert/bridges/ue3; rm -f $C/req_*.py $C/res_*.txt $C/tmp_*
  python $T/run_locked.py gpu vel-bridges --wait 240 $([ -n "$BRG_DEV" ] || echo --debuggame) -- sh "$0" inside > $L/pics_road_lock.log 2>&1
  echo "exit $?"; tail -3 $L/pics_road_lock.log; cat $C/res_00boot.txt 2>/dev/null || echo "no result"; exit
fi
[ "$BRG_LIVE" = 1 ] || [ -e $R/Content/RTS_Survival/Blueprints/Environment/Velbert/BridgesTrial/Meshes/SM_VEL_NorthBridge2_Deck.uasset ] || { echo "no trial assets yet"; exit 1; }
mkdir -p "$(dirname $X)"; cp $R/Content/RTS_Survival/Maps/GerMissions/Ger_Velbert.umap $X || exit 1
D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$([ -n "$BRG_DEV" ] && echo UnrealEditor || echo UnrealEditor-Win64-DebugGame).exe $R/RTS_Survival.uproject "-ExecCmds=py $T/terrain/vel_boot.py" \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" -unattended -nosplash -nosound -ResX=1600 -ResY=900 -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L/pics_road.log &
PID=$!; W=0
while kill -0 $PID 2>/dev/null && [ ! -f $C/res_00boot.txt ] && [ $W -lt 1500 ]; do sleep 3; W=$((W+3)); done
kill -0 $PID 2>/dev/null && [ $W -lt 1500 ] && python $T/velbert_cmd.py -c "unreal.SystemLibrary.quit_editor()" --timeout 60 > /dev/null
for k in $(seq 20); do kill -0 $PID 2>/dev/null || break; sleep 3; done
kill -0 $PID 2>/dev/null && taskkill //F //PID $(cat /proc/$PID/winpid)          # my own editor, if it hangs
wait $PID; rm -f $X; echo "editor closed after ${W}s, copy deleted: $([ -e $X ] && echo no || echo yes)"

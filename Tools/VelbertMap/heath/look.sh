#!/bin/bash
# look.sh <tag> <request.py>...: a throwaway editor in the gpu queue, runs the requests, closes. Saves nothing.
export MSYS_NO_PATHCONV=1 VELBERT_CHANNEL=heath HEATH_TAG=$1; shift
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/VelbertMap; C=V:/RR_Velbert/cmd/heath; L=V:/RR_Velbert/heath/logs
M=$R/Content/RTS_Survival/Maps/GerMissions; X=$M/Ger_Velbert/Scratch/Heath_Scratch.umap
trap 'rm -f "$X"' EXIT
mkdir -p $C; rm -f $C/req_*.py $C/res_*.txt $C/tmp_* $C/server_ready.txt
E=UnrealEditor-Win64-DebugGame.exe; D=--debuggame; [ -n "$DEV" ] && { E=UnrealEditor.exe; D=; }
python $T/run_locked.py gpu vel-heath --wait 150 $D -- D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$E $R/RTS_Survival.uproject "-ExecCmds=py $T/velbert_editor_server.py" \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" -unattended -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 -abslog=$L/look.log > $L/look_lock.log 2>&1 &
LOCK=$!
while [ ! -f $C/server_ready.txt ]; do kill -0 $LOCK 2>/dev/null || { echo "editor ended before it was ready"; tail -3 $L/look_lock.log; exit 1; }; sleep 3; done
mkdir -p $(dirname $X); cp $M/Ger_Velbert.umap $X || set --            # copied as late as possible: the newest map
echo "ready $(date +%H:%M:%S), map of $(date -r $M/Ger_Velbert.umap +%H:%M)"
for q in "$@"; do
  echo "--- $q"; python $T/velbert_cmd.py $T/heath/$q --timeout 1500 & CMD=$!
  while kill -0 $CMD 2>/dev/null; do kill -0 $LOCK 2>/dev/null || { sleep 5; kill $CMD 2>/dev/null; echo "editor ended during the request"; break; }; sleep 3; done
done
kill -0 $LOCK 2>/dev/null && python $T/velbert_cmd.py -c "unreal.SystemLibrary.quit_editor()" --timeout 60 > /dev/null
for i in $(seq 200); do kill -0 $LOCK 2>/dev/null || break; sleep 3; done
kill -0 $LOCK 2>/dev/null && echo "PROBLEM: the editor does not end"
echo "closed $(date +%H:%M:%S)"

#!/bin/bash
# run_editor.sh <ue|gpu> <timeout s per request> <request.py | python text>...   one throwaway editor, never saves a map
export MSYS_NO_PATHCONV=1 PARIS_CHANNEL=paris-catacombs-$1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/ParisMap; C=$R/Saved/Paris/cmd/paris-catacombs-$1; O=$R/Saved/Paris/catacombs/logs
KIND=$1; LIMIT=$2; shift 2
mkdir -p "$C" "$O"; rm -f "$C"/req_*.py "$C"/res_*.txt "$C"/tmp_* "$C/server_ready.txt"
RHI="-ResX=1600 -ResY=900"; [ "$KIND" = ue ] && RHI=-nullrhi
python $T/run_locked.py $KIND paris-catacombs --wait 90 -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe" \
  $R/RTS_Survival.uproject "-ExecCmds=py $T/paris_editor_server.py" "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate $RHI -abslog=$O/editor_$KIND.log > $O/lock_$KIND.log 2>&1 &
LOCK=$!
while [ ! -f "$C/server_ready.txt" ]; do
  kill -0 $LOCK 2>/dev/null || { echo "editor ended before it was ready"; tail -5 $O/lock_$KIND.log; exit 1; }
  sleep 3
done
echo "editor ready $(date +%H:%M:%S)"; RC=0
for req in "$@"; do
  echo "--- $req $(date +%H:%M:%S)"
  if [ -f "$req" ]; then python $T/paris_cmd.py "$req" --timeout $LIMIT; else python $T/paris_cmd.py -c "$req" --timeout $LIMIT; fi
  RC=$?; [ $RC -ne 0 ] && { echo "request failed ($RC)"; break; }
done
python $T/paris_cmd.py -c "unreal.SystemLibrary.quit_editor()" --timeout 60 > /dev/null
for i in $(seq 40); do kill -0 $LOCK 2>/dev/null || break; sleep 3; done
if kill -0 $LOCK 2>/dev/null; then P=$(cat "$C/server_ready.txt"); echo "closing my editor pid $P"; taskkill /PID $P /F; fi
wait $LOCK; echo "editor closed $(date +%H:%M:%S)"; exit $RC

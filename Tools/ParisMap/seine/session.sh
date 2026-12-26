#!/bin/bash
# session.sh <import|skip> <request.py>...   Runs INSIDE one lock slot (run_locked.py gpu paris-seine --debuggame -- bash session.sh ...):
# the import commandlet, then one editor with the requests. Spawning actors in a -nullrhi editor crashes in the viewport's hit proxy, so req/no_viewport.py must be the first request of such a run
# (CH=paris-seine-nav gives it its own channel).
export MSYS_NO_PATHCONV=1 PARIS_CHANNEL=${CH:-paris-seine} PYTHONDONTWRITEBYTECODE=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/ParisMap; S=$R/Saved/Paris/seine; C=$R/Saved/Paris/cmd/${CH:-paris-seine}
E=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64
M=$1; shift
if [ "$M" = import ]; then
  powershell.exe -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tee $S/status.txt
  grep -q "HANDS_OFF" $S/status.txt && { echo "owner says hands off, no import"; exit 3; }
  $E/UnrealEditor-Win64-DebugGame-Cmd.exe $R/RTS_Survival.uproject -run=pythonscript "-script=$T/seine/ue_import.py" -unattended -nosplash -nullrhi -NoLiveCoding \
    -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$S/import.log > /dev/null 2>&1
  echo "import exit $?"; grep -E "SEINE|Traceback|LogPython: Error" $S/import.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-420
  grep -q "SEINE done" $S/import.log || exit 4
fi
[ $# = 0 ] && exit 0
[ -f $S/_hold_map ] && { echo "terrain is saving the map: not opened, delete $S/_hold_map when it is done"; exit 8; }
mkdir -p "$C"; rm -f "$C"/req_*.py "$C"/res_*.txt "$C"/tmp_* "$C/server_ready.txt"
$E/UnrealEditor-Win64-DebugGame.exe $R/RTS_Survival.uproject "-ExecCmds=py $T/paris_editor_server.py" "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate $RHI -ResX=1600 -ResY=900 -abslog=$S/editor_${CH:-gpu}.log &
P=$!
for i in $(seq 200); do [ -f "$C/server_ready.txt" ] && break; kill -0 $P 2>/dev/null || { echo "editor ended early"; exit 5; }; sleep 3; done
echo "editor ready $(date +%H:%M:%S)"; RC=0
for q in "$@"; do
  echo "--- $q $(date +%H:%M:%S)"; python $T/paris_cmd.py "$T/seine/req/$q" --timeout 1500 & Q=$!
  while kill -0 $Q 2>/dev/null; do kill -0 $P 2>/dev/null || { kill $Q; echo "editor died, see editor.log"; exit 7; }; sleep 2; done
  wait $Q || { RC=6; echo "request failed"; break; }
done
python $T/paris_cmd.py -c "unreal.SystemLibrary.quit_editor()" --timeout 60 > /dev/null
for i in $(seq 40); do kill -0 $P 2>/dev/null || break; sleep 3; done
kill -0 $P 2>/dev/null && { W=$(cat "$C/server_ready.txt"); echo "closing own editor $W"; taskkill /PID $W /F; }
echo "session end $(date +%H:%M:%S)"; exit $RC

#!/bin/bash
# run_play.sh <tag> <seconds> <request.py>...   play test without graphics on its own command channel, may run beside a waiting picture session
export MSYS_NO_PATHCONV=1 PARIS_CHANNEL=paris-terrain-play PARIS_TAG=$1 PARIS_NULL=1
. D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain/own_settings.sh play
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/ParisMap; C=$R/Saved/Paris/cmd/$PARIS_CHANNEL; G=$R/Saved/Paris/terrain/logs; LIMIT=$2; shift 2
mkdir -p "$C"; rm -f "$C"/req_*.py "$C"/res_*.txt "$C/server_ready.txt"
python $T/run_locked.py ue paris-terrain -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe" \
  $R/RTS_Survival.uproject "-ExecCmds=py $T/paris_editor_server.py" "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  "$GUS" -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -nullrhi -abslog=$G/play.log > $G/play_lock.log 2>&1 &
LOCK=$!
until [ -f "$C/server_ready.txt" ]; do kill -0 $LOCK 2>/dev/null || { echo "editor ended early"; tail -n 5 $G/play_lock.log; exit 1; }; sleep 3; done
echo "editor ready $(date +%H:%M:%S)"
RC=0
for req in "$@"; do echo "--- $req $(date +%H:%M:%S)"; python $T/paris_cmd.py "$req" --timeout $LIMIT; RC=$?; [ $RC -ne 0 ] && break; done
python $T/paris_cmd.py -c "unreal.SystemLibrary.quit_editor()" --timeout 60 > /dev/null
for i in $(seq 30); do kill -0 $LOCK 2>/dev/null || break; sleep 3; done
for i in $(seq 200); do kill -0 $LOCK 2>/dev/null || break; sleep 3; done      # never by force: an editor cut off from outside can hang in Windows with all its memory
kill -0 $LOCK 2>/dev/null && echo "PROBLEM: editor $(cat "$C/server_ready.txt") does not end"
wait $LOCK; echo "editor closed $(date +%H:%M:%S)"; exit $RC

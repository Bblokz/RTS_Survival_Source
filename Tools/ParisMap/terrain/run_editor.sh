#!/bin/bash
# run_editor.sh <map|null|gpu|ue> <timeout s per request> <request.py>...
# Starts one throwaway editor under the Paris lock, sends the requests in order and closes it. Stops at the first failure.
export MSYS_NO_PATHCONV=1 PARIS_CHANNEL=paris-terrain
. D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain/own_settings.sh editor
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/ParisMap; C=$R/Saved/Paris/cmd/paris-terrain; L=$R/Saved/Paris/terrain/logs/editor.log
KIND=$1; LIMIT=$2; shift 2
mkdir -p "$C"; rm -f "$C"/req_*.py "$C"/res_*.txt "$C"/tmp_* "$C/server_ready.txt"
# DebugGame leaves code builds alone. PARIS_DEV=1: Development, for saving actors of classes DebugGame does not know yet.
EXE=UnrealEditor-Win64-DebugGame.exe; CFG=--debuggame; [ -n "$PARIS_DEV" ] && { EXE=UnrealEditor.exe; CFG=""; }
SCRIPT=paris_editor_server.py; [ -n "$PARIS_BOOT" ] && SCRIPT=terrain/paris_boot.py
if [ "$KIND" = null ]; then KIND=map; NULL=1; export PARIS_NULL=1; fi     # null = build, check and save without the graphics card (PARIS_BOOT)
GPU=""; [ "$KIND" = map -a -z "$NULL" ] && GPU="--gpu"
RHI=""; [ "$KIND" = ue -o -n "$NULL" ] && RHI="-nullrhi"           # ue = measure only, no graphics card, never saves; spawning actors crashes in it
python $T/run_locked.py $KIND paris-terrain $GPU $CFG -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" \
  $R/RTS_Survival.uproject "-ExecCmds=py $T/$SCRIPT" "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  "$GUS" -unattended -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 $RHI -abslog=$L > $R/Saved/Paris/terrain/logs/lock.log 2>&1 &
LOCK=$!
while [ ! -f "$C/server_ready.txt" ]; do
  kill -0 $LOCK 2>/dev/null || { echo "editor ended before it was ready"; tail -5 $R/Saved/Paris/terrain/logs/lock.log; exit 1; }
  sleep 3
done
echo "editor ready $(date +%H:%M:%S)"
RC=0
if [ -n "$PARIS_BOOT" ]; then
  while [ ! -f "$C/res_00boot.txt" ] && kill -0 $LOCK 2>/dev/null; do sleep 3; done
  cat "$C/res_00boot.txt" 2>/dev/null; tail -1 "$C/res_00boot.txt" 2>/dev/null | grep -q OK || { RC=1; echo "boot request failed"; set --; }
  rm -f "$C/res_00boot.txt"
fi
for req in "$@"; do
  echo "--- $req $(date +%H:%M:%S)"
  if [ -f "$req" ]; then python $T/paris_cmd.py "$req" --timeout $LIMIT; else python $T/paris_cmd.py -c "$req" --timeout $LIMIT; fi
  RC=$?
  [ $RC -ne 0 ] && { echo "request failed ($RC)"; break; }
done
python $T/paris_cmd.py -c "unreal.SystemLibrary.quit_editor()" --timeout 60 > /dev/null
for i in $(seq 40); do kill -0 $LOCK 2>/dev/null || break; sleep 3; done
for i in $(seq 200); do kill -0 $LOCK 2>/dev/null || break; sleep 3; done      # never by force: an editor cut off from outside can hang in Windows with all its memory
kill -0 $LOCK 2>/dev/null && echo "PROBLEM: editor $(cat "$C/server_ready.txt") does not end"
wait $LOCK; echo "editor closed $(date +%H:%M:%S)"
exit $RC

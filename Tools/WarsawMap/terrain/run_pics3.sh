#!/bin/bash
# run_pics3.sh: run_pics.sh with a third channel and logs, so that pictures can wait in the queue while a build runs. Usage: <map|null|gpu|ue> <timeout s per request> <request.py>...
# Starts one throwaway editor under the Warsaw lock, sends the requests in order and closes it. Stops at the first failure.
export MSYS_NO_PATHCONV=1 WARSAW_CHANNEL=terrain-pics3
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/WarsawMap; C=$R/Saved/Warsaw/cmd/terrain-pics3; L=$R/Saved/Warsaw/terrain/logs/editor_pics3.log
KIND=$1; LIMIT=$2; shift 2
mkdir -p "$C"; rm -f "$C"/req_*.py "$C"/res_*.txt "$C"/tmp_* "$C/server_ready.txt"
# DebugGame leaves code builds alone. WARSAW_DEV=1: Development, for saving actors of classes DebugGame does not know yet.
EXE=UnrealEditor-Win64-DebugGame.exe; CFG=--debuggame; [ -n "$WARSAW_DEV" ] && { EXE=UnrealEditor.exe; CFG=""; }
SCRIPT=warsaw_editor_server.py; [ -n "$WARSAW_BOOT" ] && SCRIPT=terrain/warsaw_boot.py
if [ "$KIND" = null ]; then KIND=map; NULL=1; export WARSAW_NULL=1; fi     # null = build, check and save without the graphics card (WARSAW_BOOT)
GPU=""; [ "$KIND" = map -a -z "$NULL" ] && GPU="--gpu"
RHI=""; [ "$KIND" = ue -o -n "$NULL" ] && RHI="-nullrhi"           # ue = measure only, no graphics card, never saves; spawning actors crashes in it
START=(python $T/run_locked.py $KIND terrain $GPU $CFG)
[ -n "$WARSAW_SWAP" ] && START=(python $T/swap_place.py "$WARSAW_SWAP" terrain)      # agreed by the orchestrator only: takes the queue place of another Warsaw job
"${START[@]}" -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" \
  $R/RTS_Survival.uproject "-ExecCmds=py $T/$SCRIPT" "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  -unattended -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 $RHI -abslog=$L > $R/Saved/Warsaw/terrain/logs/lock_pics3.log 2>&1 &
LOCK=$!
while [ ! -f "$C/server_ready.txt" ]; do
  kill -0 $LOCK 2>/dev/null || { echo "editor ended before it was ready"; tail -5 $R/Saved/Warsaw/terrain/logs/lock_pics3.log; exit 1; }
  sleep 3
done
echo "editor ready $(date +%H:%M:%S)"
RC=0
if [ -n "$WARSAW_BOOT" ]; then
  while [ ! -f "$C/res_00boot.txt" ] && kill -0 $LOCK 2>/dev/null; do sleep 3; done
  cat "$C/res_00boot.txt" 2>/dev/null; tail -1 "$C/res_00boot.txt" 2>/dev/null | grep -q OK || { RC=1; echo "boot request failed"; set --; }
  rm -f "$C/res_00boot.txt"
fi
for req in "$@"; do
  echo "--- $req $(date +%H:%M:%S)"
  if [ -f "$req" ]; then python $T/warsaw_cmd.py "$req" --timeout $LIMIT & else python $T/warsaw_cmd.py -c "$req" --timeout $LIMIT & fi
  CMD=$!; DEAD=""
  while kill -0 $CMD 2>/dev/null; do                    # an editor that crashes must not leave this script waiting for the whole time limit
    if ! kill -0 $LOCK 2>/dev/null; then sleep 5; kill $CMD 2>/dev/null && { DEAD=1; echo "editor ended during the request"; }; break; fi
    sleep 3
  done
  wait $CMD; RC=$?; [ -n "$DEAD" ] && RC=1
  [ $RC -ne 0 ] && { echo "request failed ($RC)"; break; }
done
kill -0 $LOCK 2>/dev/null && python $T/warsaw_cmd.py -c "unreal.SystemLibrary.quit_editor()" --timeout 60 > /dev/null
for i in $(seq 40); do kill -0 $LOCK 2>/dev/null || break; sleep 3; done
for i in $(seq 200); do kill -0 $LOCK 2>/dev/null || break; sleep 3; done      # never by force: an editor cut off from outside can hang in Windows with all its memory
kill -0 $LOCK 2>/dev/null && echo "PROBLEM: editor $(cat "$C/server_ready.txt") does not end"
wait $LOCK; echo "editor closed $(date +%H:%M:%S)"
exit $RC

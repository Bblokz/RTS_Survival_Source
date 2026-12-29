#!/bin/bash
# run_editor.sh <map|null|gpu|ue> <timeout s per request> <request.py>...
# One throwaway editor in the shared queue; sends the requests in order and closes it. Stops at the first failure.
# null = build, check and save the map without the graphics card (needs VELBERT_BOOT). gpu = pictures, saves nothing. ue = no graphics card, saves nothing.
# VELBERT_CHANNEL: a second channel lets pictures wait while a build runs. VELBERT_DEV=1: Development editor.
export MSYS_NO_PATHCONV=1 VELBERT_CHANNEL=${VELBERT_CHANNEL:-terrain}
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/VelbertMap; W=V:/RR_Velbert; C=$W/cmd/$VELBERT_CHANNEL; L=$W/terrain/logs/editor_$VELBERT_CHANNEL.log
KIND=$1; LIMIT=$2; shift 2
mkdir -p "$C" $W/terrain/logs; rm -f "$C"/req_*.py "$C"/res_*.txt "$C"/tmp_* "$C/server_ready.txt"
EXE=UnrealEditor-Win64-DebugGame.exe; CFG=--debuggame; [ -n "$VELBERT_DEV" ] && { EXE=UnrealEditor.exe; CFG=""; }
SCRIPT=velbert_editor_server.py; [ -n "$VELBERT_BOOT" ] && SCRIPT=terrain/vel_boot.py
NULL=""; if [ "$KIND" = null ]; then KIND=map; NULL=1; export VELBERT_NULL=1; fi
GPU=""; [ "$KIND" = map -a -z "$NULL" ] && GPU="--gpu"
RHI=""; [ "$KIND" = ue -o -n "$NULL" ] && RHI="-nullrhi"
python $T/run_locked.py $KIND vel-terrain $GPU $CFG -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" \
  $R/RTS_Survival.uproject "-ExecCmds=py $T/$SCRIPT" "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  -unattended -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 $RHI ${VELBERT_EXTRA:+"$VELBERT_EXTRA"} -abslog=$L > $W/terrain/logs/lock_$VELBERT_CHANNEL.log 2>&1 &
LOCK=$!
while [ ! -f "$C/server_ready.txt" ]; do
  kill -0 $LOCK 2>/dev/null || { echo "editor ended before it was ready"; tail -5 $W/terrain/logs/lock_$VELBERT_CHANNEL.log; exit 1; }
  sleep 3
done
echo "editor ready $(date +%H:%M:%S)"
RC=0
if [ -n "$VELBERT_BOOT" ]; then
  while [ ! -f "$C/res_00boot.txt" ] && kill -0 $LOCK 2>/dev/null; do sleep 3; done
  cat "$C/res_00boot.txt" 2>/dev/null; tail -1 "$C/res_00boot.txt" 2>/dev/null | grep -q OK || { RC=1; echo "boot request failed"; set --; }
  rm -f "$C/res_00boot.txt"
fi
for req in "$@"; do
  [ -f "$req" ] && req=$(cygpath -m "$req")
  echo "--- $req $(date +%H:%M:%S)"
  if [ -f "$req" ]; then python $T/velbert_cmd.py "$req" --timeout $LIMIT & else python $T/velbert_cmd.py -c "$req" --timeout $LIMIT & fi
  CMD=$!; DEAD=""
  while kill -0 $CMD 2>/dev/null; do                    # an editor that crashes must not leave this script waiting for the whole time limit
    if ! kill -0 $LOCK 2>/dev/null; then sleep 5; kill $CMD 2>/dev/null && { DEAD=1; echo "editor ended during the request"; }; break; fi
    sleep 3
  done
  wait $CMD; RC=$?; [ -n "$DEAD" ] && RC=1
  [ $RC -ne 0 ] && { echo "request failed ($RC)"; break; }
done
kill -0 $LOCK 2>/dev/null && python $T/velbert_cmd.py -c "unreal.SystemLibrary.quit_editor()" --timeout 60 > /dev/null
for i in $(seq 240); do kill -0 $LOCK 2>/dev/null || break; sleep 3; done      # never by force: an editor cut off from outside can hang in Windows with all its memory
kill -0 $LOCK 2>/dev/null && echo "PROBLEM: editor $(cat "$C/server_ready.txt") does not end"
wait $LOCK; echo "editor closed $(date +%H:%M:%S)"
exit $RC

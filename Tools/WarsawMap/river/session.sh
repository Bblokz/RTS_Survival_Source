#!/bin/bash
# session.sh <null|gpu> <request.py>...   One throwaway editor behind the Warsaw lock; runs the requests of req/ in order, then quits. Never saves.
# null = no graphics card (first request goes through terrain's boot script, before the first viewport tick); gpu = pictures.
export MSYS_NO_PATHCONV=1 WARSAW_CHANNEL=river_$1 PYTHONDONTWRITEBYTECODE=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/WarsawMap; S=$R/Saved/Warsaw/river; C=$R/Saved/Warsaw/cmd/river_$1; Q=$T/river/req
MODE=$1; shift; mkdir -p "$C" $S/game; rm -f "$C"/req_*.py "$C"/res_*.txt "$C"/tmp_* "$C/server_ready.txt"
K=gpu; X=""; SCRIPT=warsaw_editor_server.py
[ "$MODE" = null ] && { K=ue; X=-nullrhi; export RIVER_NULL=1 WARSAW_BOOT=$Q/$1; SCRIPT=terrain/warsaw_boot.py; shift; }
python $T/run_locked.py $K river --wait ${WAIT:-240} --debuggame -- python $T/landmarks/gated_editor.py D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe $R/RTS_Survival.uproject \
  "-ExecCmds=py $T/$SCRIPT" "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 $X -abslog=$S/editor_$MODE.log > $S/lock_$MODE.log 2>&1 &
P=$!
until [ -f "$C/server_ready.txt" ]; do kill -0 $P 2>/dev/null || { echo "editor ended early"; tail -3 $S/lock_$MODE.log; exit 5; }; sleep 3; done
echo "editor ready $(date +%H:%M:%S)"; RC=0
if [ -n "$WARSAW_BOOT" ]; then
  until [ -f "$C/res_00boot.txt" ]; do kill -0 $P 2>/dev/null || { echo "editor died"; exit 7; }; sleep 3; done
  cat "$C/res_00boot.txt"; tail -1 "$C/res_00boot.txt" | grep -q OK || { RC=6; set --; }; rm -f "$C/res_00boot.txt"
fi
for q in "$@"; do
  echo "--- $q $(date +%H:%M:%S)"; python $T/warsaw_cmd.py "$Q/$q" --timeout 1500 & W=$!
  while kill -0 $W 2>/dev/null; do kill -0 $P 2>/dev/null || { kill $W; echo "editor died, see editor_$MODE.log"; exit 7; }; sleep 2; done
  wait $W || { RC=6; echo "request failed"; break; }
done
python $T/warsaw_cmd.py -c "unreal.SystemLibrary.quit_editor()" --timeout 90 > /dev/null
for i in $(seq 200); do kill -0 $P 2>/dev/null || break; sleep 3; done
kill -0 $P 2>/dev/null && echo "PROBLEM: editor $(cat "$C/server_ready.txt") does not end"
echo "session end $(date +%H:%M:%S)"; exit $RC

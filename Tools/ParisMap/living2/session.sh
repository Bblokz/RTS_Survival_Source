#!/bin/bash
# session.sh <ue|gpu|map> <timeout s per request> <request.py>...
# One throwaway DebugGame editor on a PRIVATE COPY of Coop_Paris (never the real map). Runs the requests in order, quits by itself.
# LIV2_FROM=<file.umap>: copy this map file instead of the real one.
# LIV2_MAP=<package>: open this map instead of a copy (nothing is copied then).  LIV2_DEV=1: Development editor.  ue = no graphics card.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/ParisMap; NAME=${LIV2_NAME:-main}
export PARIS_CHANNEL=paris-living2-$NAME
C=$R/Saved/Paris/cmd/$PARIS_CHANNEL; LOGS=$R/Saved/Paris/living2/logs
HOME2=$R/Content/RTS_Survival/Blueprints/Environment/Paris/Living2
KIND=$1; LIMIT=$2; shift 2
mkdir -p "$C" "$LOGS" "$HOME2"; rm -f "$C"/req_*.py "$C"/res_*.txt "$C"/tmp_* "$C/server_ready.txt"
if [ -z "$LIV2_MAP" ]; then
  export LIV2_MAP=/Game/RTS_Survival/Blueprints/Environment/Paris/Living2/TMP_Paris_$NAME; COPY=$HOME2/TMP_Paris_$NAME.umap
  cp "${LIV2_FROM:-$R/Content/RTS_Survival/Maps/COOP/Coop_Paris.umap}" "$COPY" || exit 1
fi
. D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2/own_settings.sh session_$NAME; shared_state before
EXE=UnrealEditor-Win64-DebugGame.exe; CFG=--debuggame; [ -n "$LIV2_DEV" ] && { EXE=UnrealEditor.exe; CFG=""; }
RHI="-nullrhi"; GPU=""; [ "$KIND" = gpu ] && RHI=""      # map: the right to save, but without the graphics card
python $T/run_locked.py $KIND paris-living2 $GPU $CFG -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" \
  $R/RTS_Survival.uproject "-ExecCmds=py $T/paris_editor_server.py" "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  "$GUS" -unattended -nosplash -NoLiveCoding ${LIV2_AUDIO:--nosound} -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 $RHI -abslog=$LOGS/session_$NAME.log > $LOGS/lock_$NAME.log 2>&1 &
LOCK=$!
until [ -f "$C/server_ready.txt" ]; do kill -0 $LOCK 2>/dev/null || { echo "editor ended early"; tail -n 5 $LOGS/lock_$NAME.log; rm -f "$COPY"; exit 1; }; sleep 3; done
echo "editor ready $(date +%H:%M:%S)"
RC=0
for req in $LIV2_FIRST "$T/living2/req_open.py" "$@"; do      # LIV2_FIRST=<request.py>: runs before the map is opened
  echo "--- $req $(date +%H:%M:%S)"; python $T/living2/send.py "$req" --timeout $LIMIT & SEND=$!
  while kill -0 $SEND 2>/dev/null; do kill -0 $LOCK 2>/dev/null || { sleep 5; kill $SEND 2>/dev/null && echo "PROBLEM: the editor ended during this step, see session_$NAME.log"; break; }; sleep 1; done
  wait $SEND; RC=$?; [ $RC -ne 0 ] && break; done
python $T/living2/send.py -c "unreal.SystemLibrary.quit_editor()" --timeout 60 > /dev/null
for i in $(seq 230); do kill -0 $LOCK 2>/dev/null || break; sleep 3; done      # never by force
shared_state after
kill -0 $LOCK 2>/dev/null && echo "PROBLEM: editor $(cat "$C/server_ready.txt") does not end"
wait $LOCK; echo "editor closed $(date +%H:%M:%S)"
[ -n "$COPY" ] && [ -z "$LIV2_KEEP" ] && rm -f "$COPY"      # LIV2_KEEP=1: the copy stays for a -game run; delete it afterwards
exit $RC

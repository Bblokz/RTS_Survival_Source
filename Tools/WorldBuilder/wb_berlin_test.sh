#!/bin/bash
# Plays main's Berlin co-op checks with the DebugGame editor of this worktree, without the graphics card and without sound.
# Usage: wb_berlin_test.sh <Opening|Alarm|Relay|Grants|Supply|Loss|Win|Return> [minutes]. Runs main's own script with this
# worktree's paths. Coop_Berlin.umap is not in git: copy it from the main project first. Never beside another co-op run (one port).
CASE=${1:?case}; MINUTES=${2:-20}
ROOT=D:/UE5Projects/RTS_WorldBuilder; OUT=$ROOT/Saved/WorldBuilder/berlin
PLAY=$ROOT/Source/Tools/Multiplayer/coop/berlin/play
mkdir -p "$OUT"
sed -e 's#D:\\UE5Projects\\RTS_Survival#D:\\UE5Projects\\RTS_WorldBuilder#' -e 's#\\RTS_Survival\.uproject#\\RTS_SurvivalWorldBuilder.uproject#' \
  -e "s#\\\$PSScriptRoot#'$PLAY'#" "$PLAY/play_coop_berlin.ps1" > "$OUT/play.ps1"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$OUT/play.ps1" -Check -Case "$CASE" -Minutes "$MINUTES" -DebugGame -GameArguments='-nullrhi -nosound'
CODE=$?
RUN=$(ls -td $ROOT/Saved/Multiplayer/berlin/play/*/ | head -1)
for SIDE in host guest; do
  echo "== $SIDE $RUN"
  grep -oE "BERLIN check=.*" "$RUN/$SIDE.log" | cut -c1-220 | tail -30
  grep -E "Fatal error|Assertion failed|Ensure condition|match start refused|RTS_NET_UNTOLD|Error: " "$RUN/$SIDE.log" | cut -c1-240 | sed 's/^\[[^]]*\]\[[^]]*\]//' | sort | uniq -c | sort -rn | head -15
done
[ $CODE = 0 ] && echo "Berlin $CASE RESULT PASS" || echo "Berlin $CASE RESULT FAIL ($CODE)"
exit $CODE

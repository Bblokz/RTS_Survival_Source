# source me. At most one job of the mission has the big map open, because memory is short.
#   queue_game <command...>   outside a slot: queues once no other game of ours runs, and again when the map was taken after all
#   take_game                 inside a slot: takes the map, or ends the job with code 76 after 3 minutes, so that slot and card are free again
# The map is only ever taken by a job that already holds its slot, so its owner is always a game that runs and ends.
# (Until 2026-12-25 a job took it before it queued: two of our jobs then waited for each other and held the graphics card for 20 minutes.)
# A lock whose owner is gone is taken over.
GAME_LOCK=${GAME_LOCK:-/d/UE5Projects/RTS_Survival/Saved/Warsaw/mission/logs/big_map.lock}
GAME_WAIT=${GAME_WAIT:-180}
GAME_BUSY=76
# A game only opens on a build that has gone through the short crash run (smoke.sh writes its stamp here); WAR_SMOKE=1 is that run itself.
GAME_DLL=/d/UE5Projects/RTS_Survival/Binaries/Win64/UnrealEditor-RTS_Survival.dll
PROVEN=${PROVEN:-/d/UE5Projects/RTS_Survival/Saved/Warsaw/mission/builds/proven.txt}
is_proven() { [ -n "$WAR_SMOKE" ] || { local S; S=$(stat -c %Y "$GAME_DLL" 2>/dev/null) && grep -qx "$S" "$PROVEN" 2>/dev/null; }; }
# Known to crash: nothing of ours opens on it. Wait for the next build.
is_bad() { grep -qx "$(stat -c %Y "$GAME_DLL" 2>/dev/null)" "${PROVEN%/*}/bad.txt" 2>/dev/null; }
# Inside the slot, with the map taken: the crash run first when this build has none, then the job itself in the same slot. Nobody can link
# while an editor holds a slot, so the proof stays true until the slot goes back. NEEDS_PROOF= (empty): commandlets need none.
prove_here() {
  is_proven && return 0
  is_bad && { echo "one_game: this build crashed in its crash run, slot given back"; exit $GAME_BUSY; }
  echo "one_game: crash run first $(date +%T)"
  env -u CAMPAIGN -u VOICES -u EXTRA_OPTIONS WARSAW_IN_SLOT=1 WAR_HAS_GAME=1 bash ${SMOKE_SH:-/d/UE5Projects/RTS_Survival/Saved/Warsaw/mission/tools/smoke.sh}
  is_proven && return 0
  is_bad && exit $GAME_BUSY
  echo "one_game: the crash run did not end normally, job ended"; exit 1
}
# While this file stands nobody of ours opens a big map: somebody saves it.
map_is_held() { [ -e /d/UE5Projects/RTS_Survival/Saved/Warsaw/mission/logs/hold_map ]; }
clear_dead_game() {
  local OWNER; OWNER=$(cat "$GAME_LOCK/pid" 2>/dev/null)
  if [ -n "$OWNER" ] && ! kill -0 "$OWNER" 2>/dev/null; then rm -rf "$GAME_LOCK"; fi
  # Ended between taking the lock and signing it.
  if [ -z "$OWNER" ] && [ -n "$(find "$GAME_LOCK" -maxdepth 0 -mmin +1 2>/dev/null)" ]; then rm -rf "$GAME_LOCK"; fi
}
take_game() {
  local END=$((SECONDS + GAME_WAIT))
  [ -n "$WAR_HAS_GAME" ] && return 0
  map_is_held && { echo "one_game: the map is held for a save (logs/hold_map), slot given back"; exit $GAME_BUSY; }
  trap give_game EXIT
  while true; do
    clear_dead_game
    mkdir "$GAME_LOCK" 2>/dev/null && break
    [ $SECONDS -ge $END ] && { echo "one_game: another job of ours has the big map, slot given back"; exit $GAME_BUSY; }
    sleep 5
  done
  echo $$ > "$GAME_LOCK/pid"
  [ -z "${NEEDS_PROOF-1}" ] || prove_here
}
give_game() { [ "$(cat "$GAME_LOCK/pid" 2>/dev/null)" = "$$" ] && rm -rf "$GAME_LOCK"; return 0; }
queue_game() {
  local CODE=$GAME_BUSY
  while [ $CODE = $GAME_BUSY ]; do
    while clear_dead_game; [ -d "$GAME_LOCK" ] || is_bad || map_is_held; do sleep ${GAME_LOOK:-10}; done
    "$@"; CODE=$?
  done
  return $CODE
}

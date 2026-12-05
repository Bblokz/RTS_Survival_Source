#!/usr/bin/env bash
# Lock helpers shared by the Roof Grenade Launcher kit's runners (source this file).
# take_lock <name>: atomic mkdir of Saved/AgentLocks/<name>; for the DebugGame lock it then also waits until no
# UnrealEditor-Win64-DebugGame* process runs (a DebugGame editor may run without anyone holding the lock).
LOCKS="/d/UE5Projects/RTS_Survival/Saved/AgentLocks"

take_lock() {
  until mkdir "$LOCKS/$1" 2>/dev/null; do sleep 15; done
  echo "roof-grenade $(date)" > "$LOCKS/$1/owner.txt"
  if [ "$1" = debuggame_build.lockdir ]; then
    while tasklist 2>/dev/null | grep -qi "UnrealEditor-Win64-DebugGame"; do sleep 15; done
  fi
  echo "LOCK $1 taken $(date)"
}

release_lock() {
  rm -rf "${LOCKS:?}/$1"
}

#!/bin/bash
# save_when_free.sh   Waits for the coordinator's three conditions of 26 December, then runs go_live_dusk.sh once.  After a failed build it waits for the next one.
R=D:/UE5Projects/RTS_Survival; K=$R/Saved/Paris/locks; DLL=$R/Binaries/Win64/UnrealEditor-RTS_Survival.dll; SINCE=$(date -d "2026-12-26 20:28:00" +%s); MD5=5ae9aab7dbbdff8cf84b6fe66b294ef1; SAID=""
export LIV2_DEV=1                                           # save and check with the Development editor and the new DLL
building() { [ -f $K/build.owner ] && ! grep -qs "cfg=dbg" $K/build.owner; }      # a DebugGame build has its own DLL and does not count
say() { [ "$1" = "$SAID" ] || { SAID=$1; echo "$(date +%H:%M:%S) $1"; }; }
for i in $(seq 1080); do                                    # three hours
  if building; then say "waiting for the build: $(cat $K/build.owner 2>/dev/null)"; sleep 10; continue; fi
  sleep 5; building && continue
  [ "$(stat -c %Y $DLL)" -gt $SINCE ] || { say "waiting for a new DLL: no build runs, and the DLL is still from $(date -r $DLL +%H:%M:%S)"; continue; }
  OPEN=$(powershell -NoProfile -Command "Get-CimInstance Win32_Process | Where-Object { \$_.Name -match 'Unreal|RTS_Survival' -and \$_.CommandLine -match 'Coop_Paris' } | ForEach-Object { \$_.ProcessId }" | tr -d '\r' | tr '\n' ' ')
  [ -n "$OPEN" ] && { say "waiting: these programs have Coop_Paris on their command line: $OPEN"; sleep 10; continue; }
  grep -qs ruins-fall $K/*.owner && { say "waiting for ruins-fall to end: $(grep -hs ruins-fall $K/*.owner | head -1)"; sleep 10; continue; }
  python -c "open('$R/Content/RTS_Survival/Maps/COOP/Coop_Paris.umap','r+b').close()" 2>/dev/null || { say "waiting: the map file is held"; sleep 10; continue; }
  S=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r'); [ "$S" = AWAY ] || { say "waiting: the owner is $S"; sleep 30; continue; }
  [ "$(md5sum $R/Content/RTS_Survival/Maps/COOP/Coop_Paris.umap | cut -c1-32)" = $MD5 ] || { echo "STOP: Coop_Paris has another md5. Nothing saved."; exit 11; }
  echo "$(date +%H:%M:%S) all conditions are true: DLL $(date -r $DLL +%H:%M:%S), owner $S, md5 as agreed"
  bash $R/Source/Tools/ParisMap/light3/go_live_dusk.sh map-is-free $MD5; exit $?
done
echo "STOP: three hours are over. Nothing saved."; exit 12

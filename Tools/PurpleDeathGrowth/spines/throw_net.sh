#!/bin/bash
# A real two-player match of Paris on this PC, DebugGame, without the graphics card: does the guest see the soldiers that a scythe throws flat, and do the dead fall the same way there?
# usage: throw_net.sh [0|1] [minutes]   Output: Saved/Paris/mission/play/<date>_Play/host.log, guest.log; read them with throw.py. Both games have their own clock.
R=D:/UE5Projects/RTS_Survival; S=$R/Source/Tools/PurpleDeathGrowth/spines; V=${1:-1}
if [ -z "$PDS_INSIDE" ]; then
  export PDS_INSIDE=1
  for TRY in $(seq 40); do                      # 75 = not enough memory: give the slot back and ask again
    python $R/Source/Tools/ParisMap/run_locked.py ue pd-spines --wait 600 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" $S/throw_net.sh "$@"
    RC=$?; [ $RC -ne 75 ] && exit $RC; sleep 60
  done
  exit 75
fi
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1
# play_paris.ps1 starts the Development build; this change is tried in DebugGame.
COPY=$R/Saved/PurpleFaction/units/spines/play_debuggame.ps1
sed 's/UnrealEditor\.exe/UnrealEditor-Win64-DebugGame.exe/' $R/Source/Tools/ParisMap/mission/play_paris.ps1 > $COPY
grep -q DebugGame.exe $COPY || exit 9
powershell -NoProfile -ExecutionPolicy Bypass -File $COPY -Case Play -Map real -Blind guest -Minutes ${2:-15} \
  "-HostExtra:-PurpleDeathScytheThrows=$V -PurpleDeathScript=$S/scripts/throw_host.txt" "-GuestExtra:-PurpleDeathScript=$S/scripts/throw_guest.txt"
RC=$?; rm -f $COPY; ls -td $R/Saved/Paris/mission/play/*_Play | head -1; exit $RC
